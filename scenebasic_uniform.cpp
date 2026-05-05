#include "scenebasic_uniform.h"
#include "helper/scenerunner.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <iostream>
#include <vector>
#define NOMINMAX

using std::string;
using std::cerr;
using std::endl;
using std::vector;

#include "helper/glutils.h"

#define TINYGLTF_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "thirdparty/tinygltf/tiny_gltf.h"

using glm::vec3;
using glm::mat4;
using glm::mat3;

SceneBasic_Uniform::SceneBasic_Uniform() : 
    angle(0.0f), modelLoaded(false), modelIndexCount(0),
    modelVAO(0), modelVBO(0), modelNBO(0), modelEBO(0),
    modelUVBO(0), modelTangentBO(0),
    baseColorTex(0), normalMapTex(0),
    starVAO(0), starVBO(0), starNBO(0), starEBO(0),
    starUVBO(0), starIndexCount(0), starModelLoaded(false), starBaseColorTex(0),
    skyboxVAO(0), skyboxVBO(0), cubemapTexture(0),
    fbo(0), fboColorTex(0), fboDepthRBO(0), quadVAO(0), quadVBO(0),
    sphereVAO(0), sphereVBO(0), sphereEBO(0), sphereIndexCount(0),
    floorVAO(0), floorVBO(0),
    particleVAO(0), particleVBO(0),
    gameState(GameState::START), score(0.0f), gameTime(0.0f), 
    spawnTimer(0.0f), starSpawnTimer(0.0f), lastTime(0.0f), deltaTime(0.0f),
    shakeIntensity(0.0f), shakeTime(0.0f), damageFlash(0.0f),
    chromaticAber(0.0f), vignetteStrength(0.3f),
    freeCameraMode(false), cameraYaw(0.0f), cameraPitch(45.0f),
    cameraDistance(25.0f), cameraTarget(0.0f) {}

void SceneBasic_Uniform::compile()
{
    try {
        progBlinnPhong.compileShader("shader/blinn_phong.vert");
        progBlinnPhong.compileShader("shader/blinn_phong.frag");
        progBlinnPhong.link();

        progSkybox.compileShader("shader/skybox.vert");
        progSkybox.compileShader("shader/skybox.frag");
        progSkybox.link();

        progPostProcess.compileShader("shader/postprocess.vert");
        progPostProcess.compileShader("shader/postprocess.frag");
        progPostProcess.link();

        progParticle.compileShader("shader/particle.vert");
        progParticle.compileShader("shader/particle.frag");
        progParticle.link();
    } catch (GLSLProgramException &e) {
        cerr << e.what() << endl;
        exit(EXIT_FAILURE);
    }
}

void SceneBasic_Uniform::loadModel(const std::string& path)
{
    tinygltf::Model gltf;
    tinygltf::TinyGLTF loader;
    std::string err, warn;

    bool ret = loader.LoadBinaryFromFile(&gltf, &err, &warn, path);
    if (!warn.empty()) cerr << "GLTF Warning: " << warn << endl;
    if (!err.empty()) cerr << "GLTF Error: " << err << endl;
    if (!ret) {
        cerr << "Failed to load GLB: " << path << endl;
        return;
    }

    if (gltf.meshes.empty()) return;

    vector<float> positions, normals, uvs, tangents;
    vector<unsigned int> indices;

    for (const auto& mesh : gltf.meshes) {
        for (const auto& prim : mesh.primitives) {
            unsigned int vertexOffset = positions.size() / 3;

            auto extractAttr = [&](const char* name, int compCount) -> vector<float> {
                vector<float> result;
                if (!prim.attributes.count(name)) return result;
                const tinygltf::Accessor& acc = gltf.accessors[prim.attributes.at(name)];
                const tinygltf::BufferView& bv = gltf.bufferViews[acc.bufferView];
                const tinygltf::Buffer& buf = gltf.buffers[bv.buffer];
                const float* data = reinterpret_cast<const float*>(&buf.data[bv.byteOffset + acc.byteOffset]);
                for (size_t i = 0; i < acc.count * compCount; i++)
                    result.push_back(data[i]);
                return result;
            };

            auto pos = extractAttr("POSITION", 3);
            auto norm = extractAttr("NORMAL", 3);
            auto uv = extractAttr("TEXCOORD_0", 2);
            auto tan = extractAttr("TANGENT", 4);

            positions.insert(positions.end(), pos.begin(), pos.end());
            normals.insert(normals.end(), norm.begin(), norm.end());
            uvs.insert(uvs.end(), uv.begin(), uv.end());
            tangents.insert(tangents.end(), tan.begin(), tan.end());

            if (prim.indices >= 0) {
                const tinygltf::Accessor& acc = gltf.accessors[prim.indices];
                const tinygltf::BufferView& bv = gltf.bufferViews[acc.bufferView];
                const tinygltf::Buffer& buf = gltf.buffers[bv.buffer];
                const unsigned char* dataPtr = &buf.data[bv.byteOffset + acc.byteOffset];
                for (size_t i = 0; i < acc.count; i++) {
                    unsigned int idx = 0;
                    if (acc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT)
                        idx = reinterpret_cast<const unsigned short*>(dataPtr)[i];
                    else if (acc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT)
                        idx = reinterpret_cast<const unsigned int*>(dataPtr)[i];
                    else
                        idx = dataPtr[i];
                    indices.push_back(idx + vertexOffset);
                }
            }

            if (baseColorTex == 0 && prim.material >= 0 && prim.material < (int)gltf.materials.size()) {
                const tinygltf::Material& mat = gltf.materials[prim.material];
                
                auto loadTexFromGLTF = [&](int texIndex) -> GLuint {
                    if (texIndex < 0) return 0;
                    const tinygltf::Texture& tex = gltf.textures[texIndex];
                    if (tex.source < 0) return 0;
                    const tinygltf::Image& img = gltf.images[tex.source];
                    
                    GLuint texID;
                    glGenTextures(1, &texID);
                    glBindTexture(GL_TEXTURE_2D, texID);
                    
                    GLenum format = (img.component == 4) ? GL_RGBA : GL_RGB;
                    glTexImage2D(GL_TEXTURE_2D, 0, format, img.width, img.height, 0, format, GL_UNSIGNED_BYTE, img.image.data());
                    glGenerateMipmap(GL_TEXTURE_2D);
                    
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                    
                    return texID;
                };

                if (mat.pbrMetallicRoughness.baseColorTexture.index >= 0) {
                    baseColorTex = loadTexFromGLTF(mat.pbrMetallicRoughness.baseColorTexture.index);
                    std::cout << "Loaded baseColor texture" << endl;
                }
                if (mat.normalTexture.index >= 0) {
                    normalMapTex = loadTexFromGLTF(mat.normalTexture.index);
                    std::cout << "Loaded normal map" << endl;
                }
            }
        }
    }

    modelIndexCount = static_cast<GLsizei>(indices.size());

    glGenVertexArrays(1, &modelVAO);
    glBindVertexArray(modelVAO);

    glGenBuffers(1, &modelVBO);
    glBindBuffer(GL_ARRAY_BUFFER, modelVBO);
    glBufferData(GL_ARRAY_BUFFER, positions.size() * sizeof(float), positions.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(0);

    glGenBuffers(1, &modelNBO);
    glBindBuffer(GL_ARRAY_BUFFER, modelNBO);
    glBufferData(GL_ARRAY_BUFFER, normals.size() * sizeof(float), normals.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(1);

    if (!uvs.empty()) {
        glGenBuffers(1, &modelUVBO);
        glBindBuffer(GL_ARRAY_BUFFER, modelUVBO);
        glBufferData(GL_ARRAY_BUFFER, uvs.size() * sizeof(float), uvs.data(), GL_STATIC_DRAW);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glEnableVertexAttribArray(2);
    }

    if (!tangents.empty()) {
        glGenBuffers(1, &modelTangentBO);
        glBindBuffer(GL_ARRAY_BUFFER, modelTangentBO);
        glBufferData(GL_ARRAY_BUFFER, tangents.size() * sizeof(float), tangents.data(), GL_STATIC_DRAW);
        glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 0, nullptr);
        glEnableVertexAttribArray(3);
    }

    glGenBuffers(1, &modelEBO);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, modelEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

    glBindVertexArray(0);

    modelLoaded = true;
}

GLuint SceneBasic_Uniform::loadCubemap(const std::vector<std::string>& faces)
{
    GLuint texID;
    glGenTextures(1, &texID);
    glBindTexture(GL_TEXTURE_CUBE_MAP, texID);

    int w, h, ch;
    for (int i = 0; i < 6; i++) {
        unsigned char* data = stbi_load(faces[i].c_str(), &w, &h, &ch, 0);
        if (data) {
            GLenum format = (ch == 4) ? GL_RGBA : GL_RGB;
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, format, w, h, 0, format, GL_UNSIGNED_BYTE, data);
            stbi_image_free(data);
        } else {
            cerr << "Cubemap load failed: " << faces[i] << endl;
        }
    }

    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    return texID;
}

void SceneBasic_Uniform::setupSkybox()
{
    float skyboxVertices[] = {
        -1.0f,  1.0f, -1.0f,  -1.0f, -1.0f, -1.0f,   1.0f, -1.0f, -1.0f,
         1.0f, -1.0f, -1.0f,   1.0f,  1.0f, -1.0f,  -1.0f,  1.0f, -1.0f,

        -1.0f, -1.0f,  1.0f,  -1.0f, -1.0f, -1.0f,  -1.0f,  1.0f, -1.0f,
        -1.0f,  1.0f, -1.0f,  -1.0f,  1.0f,  1.0f,  -1.0f, -1.0f,  1.0f,

         1.0f, -1.0f, -1.0f,   1.0f, -1.0f,  1.0f,   1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,   1.0f,  1.0f, -1.0f,   1.0f, -1.0f, -1.0f,

        -1.0f, -1.0f,  1.0f,  -1.0f,  1.0f,  1.0f,   1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,   1.0f, -1.0f,  1.0f,  -1.0f, -1.0f,  1.0f,

        -1.0f,  1.0f, -1.0f,   1.0f,  1.0f, -1.0f,   1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,  -1.0f,  1.0f,  1.0f,  -1.0f,  1.0f, -1.0f,

        -1.0f, -1.0f, -1.0f,  -1.0f, -1.0f,  1.0f,   1.0f, -1.0f, -1.0f,
         1.0f, -1.0f, -1.0f,  -1.0f, -1.0f,  1.0f,   1.0f, -1.0f,  1.0f
    };

    glGenVertexArrays(1, &skyboxVAO);
    glGenBuffers(1, &skyboxVBO);
    glBindVertexArray(skyboxVAO);
    glBindBuffer(GL_ARRAY_BUFFER, skyboxVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(skyboxVertices), skyboxVertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);

    vector<string> faces = {
        "textures/right.jpg", "textures/left.jpg",
        "textures/top.jpg", "textures/bottom.jpg",
        "textures/front.jpg", "textures/back.jpg"
    };
    cubemapTexture = loadCubemap(faces);
}

void SceneBasic_Uniform::setupFramebuffer()
{
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    glGenTextures(1, &fboColorTex);
    glBindTexture(GL_TEXTURE_2D, fboColorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fboColorTex, 0);

    glGenRenderbuffers(1, &fboDepthRBO);
    glBindRenderbuffer(GL_RENDERBUFFER, fboDepthRBO);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, fboDepthRBO);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        cerr << "Framebuffer not complete!" << endl;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void SceneBasic_Uniform::setupQuad()
{
    float quadVerts[] = {
        -1.0f,  1.0f,  0.0f, 1.0f,
        -1.0f, -1.0f,  0.0f, 0.0f,
         1.0f, -1.0f,  1.0f, 0.0f,

        -1.0f,  1.0f,  0.0f, 1.0f,
         1.0f, -1.0f,  1.0f, 0.0f,
         1.0f,  1.0f,  1.0f, 1.0f
    };

    glGenVertexArrays(1, &quadVAO);
    glGenBuffers(1, &quadVBO);
    glBindVertexArray(quadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVerts), quadVerts, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);
}

void SceneBasic_Uniform::createSphere(float radius, int sectors, int stacks)
{
    vector<float> vertices;
    vector<unsigned int> indices;

    float sectorStep = 2 * 3.14159265f / sectors;
    float stackStep = 3.14159265f / stacks;

    for (int i = 0; i <= stacks; ++i) {
        float stackAngle = 3.14159265f / 2 - i * stackStep;
        float xy = radius * cosf(stackAngle);
        float z = radius * sinf(stackAngle);

        for (int j = 0; j <= sectors; ++j) {
            float sectorAngle = j * sectorStep;
            float x = xy * cosf(sectorAngle);
            float y = xy * sinf(sectorAngle);

            vertices.push_back(x);
            vertices.push_back(z);
            vertices.push_back(y);

            float nx = x / radius;
            float ny = z / radius;
            float nz = y / radius;
            vertices.push_back(nx);
            vertices.push_back(ny);
            vertices.push_back(nz);

            float s = (float)j / sectors;
            float t = (float)i / stacks;
            vertices.push_back(s);
            vertices.push_back(t);
        }
    }

    for (int i = 0; i < stacks; ++i) {
        int k1 = i * (sectors + 1);
        int k2 = k1 + sectors + 1;

        for (int j = 0; j < sectors; ++j, ++k1, ++k2) {
            if (i != 0) {
                indices.push_back(k1);
                indices.push_back(k2);
                indices.push_back(k1 + 1);
            }
            if (i != (stacks - 1)) {
                indices.push_back(k1 + 1);
                indices.push_back(k2);
                indices.push_back(k2 + 1);
            }
        }
    }

    sphereIndexCount = static_cast<GLsizei>(indices.size());

    glGenVertexArrays(1, &sphereVAO);
    glBindVertexArray(sphereVAO);

    glGenBuffers(1, &sphereVBO);
    glBindBuffer(GL_ARRAY_BUFFER, sphereVBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(2);

    glGenBuffers(1, &sphereEBO);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sphereEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

    glBindVertexArray(0);
}

void SceneBasic_Uniform::renderSphere()
{
    glBindVertexArray(sphereVAO);
    glDrawElements(GL_TRIANGLES, sphereIndexCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

void SceneBasic_Uniform::createFloorQuad()
{
    const float halfX = 12.0f;
    const float halfZ = 10.0f;
    
    float floorVerts[] = {
        -halfX, 0.0f, -halfZ,  0.0f, 1.0f, 0.0f,  0.0f, 0.0f,
        -halfX, 0.0f,  halfZ,  0.0f, 1.0f, 0.0f,  0.0f, 1.0f,
         halfX, 0.0f,  halfZ,  0.0f, 1.0f, 0.0f,  1.0f, 1.0f,

        -halfX, 0.0f, -halfZ,  0.0f, 1.0f, 0.0f,  0.0f, 0.0f,
         halfX, 0.0f,  halfZ,  0.0f, 1.0f, 0.0f,  1.0f, 1.0f,
         halfX, 0.0f, -halfZ,  0.0f, 1.0f, 0.0f,  1.0f, 0.0f
    };
    
    glGenVertexArrays(1, &floorVAO);
    glGenBuffers(1, &floorVBO);
    
    glBindVertexArray(floorVAO);
    glBindBuffer(GL_ARRAY_BUFFER, floorVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(floorVerts), floorVerts, GL_STATIC_DRAW);
    
    // position
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    // normal
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    // uv
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(2);
    
    glBindVertexArray(0);
}

void SceneBasic_Uniform::renderFloorQuad()
{
    glBindVertexArray(floorVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}

void SceneBasic_Uniform::renderModel()
{
    if (!modelLoaded) return;
    glBindVertexArray(modelVAO);
    glDrawElements(GL_TRIANGLES, modelIndexCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

void SceneBasic_Uniform::renderSkybox()
{
    glDepthFunc(GL_LEQUAL);
    progSkybox.use();

    mat4 skyView = mat4(mat3(view));
    progSkybox.setUniform("view", skyView);
    progSkybox.setUniform("projection", projection);

    glBindVertexArray(skyboxVAO);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cubemapTexture);
    progSkybox.setUniform("skybox", 0);
    glDrawArrays(GL_TRIANGLES, 0, 36);
    glBindVertexArray(0);
    glDepthFunc(GL_LESS);
}

void SceneBasic_Uniform::renderQuad()
{
    glBindVertexArray(quadVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}

void SceneBasic_Uniform::loadStarModel(const std::string& path)
{
    tinygltf::Model gltf;
    tinygltf::TinyGLTF loader;
    std::string err, warn;

    bool ret = loader.LoadBinaryFromFile(&gltf, &err, &warn, path);
    if (!warn.empty()) cerr << "GLTF Warning: " << warn << endl;
    if (!err.empty()) cerr << "GLTF Error: " << err << endl;
    if (!ret) {
        cerr << "Failed to load GLB: " << path << endl;
        return;
    }

    if (gltf.meshes.empty()) return;

    vector<float> positions, normals, uvs;
    vector<unsigned int> indices;

    for (const auto& mesh : gltf.meshes) {
        for (const auto& prim : mesh.primitives) {
            unsigned int vertexOffset = positions.size() / 3;

            auto extractAttr = [&](const char* name, int compCount) -> vector<float> {
                vector<float> result;
                if (!prim.attributes.count(name)) return result;
                const tinygltf::Accessor& acc = gltf.accessors[prim.attributes.at(name)];
                const tinygltf::BufferView& bv = gltf.bufferViews[acc.bufferView];
                const tinygltf::Buffer& buf = gltf.buffers[bv.buffer];
                const float* data = reinterpret_cast<const float*>(&buf.data[bv.byteOffset + acc.byteOffset]);
                for (size_t i = 0; i < acc.count * compCount; i++)
                    result.push_back(data[i]);
                return result;
            };

            auto pos = extractAttr("POSITION", 3);
            auto norm = extractAttr("NORMAL", 3);
            auto uv = extractAttr("TEXCOORD_0", 2);

            positions.insert(positions.end(), pos.begin(), pos.end());
            normals.insert(normals.end(), norm.begin(), norm.end());
            uvs.insert(uvs.end(), uv.begin(), uv.end());

            if (prim.indices >= 0) {
                const tinygltf::Accessor& acc = gltf.accessors[prim.indices];
                const tinygltf::BufferView& bv = gltf.bufferViews[acc.bufferView];
                const tinygltf::Buffer& buf = gltf.buffers[bv.buffer];
                const unsigned char* dataPtr = &buf.data[bv.byteOffset + acc.byteOffset];
                for (size_t i = 0; i < acc.count; i++) {
                    unsigned int idx = 0;
                    if (acc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT)
                        idx = reinterpret_cast<const unsigned short*>(dataPtr)[i];
                    else if (acc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT)
                        idx = reinterpret_cast<const unsigned int*>(dataPtr)[i];
                    else
                        idx = dataPtr[i];
                    indices.push_back(idx + vertexOffset);
                }
            }

            if (starBaseColorTex == 0 && prim.material >= 0 && prim.material < (int)gltf.materials.size()) {
                const tinygltf::Material& mat = gltf.materials[prim.material];
                
                auto loadTexFromGLTF = [&](int texIndex) -> GLuint {
                    if (texIndex < 0) return 0;
                    const tinygltf::Texture& tex = gltf.textures[texIndex];
                    if (tex.source < 0) return 0;
                    const tinygltf::Image& img = gltf.images[tex.source];
                    
                    GLuint texID;
                    glGenTextures(1, &texID);
                    glBindTexture(GL_TEXTURE_2D, texID);
                    
                    GLenum format = (img.component == 4) ? GL_RGBA : GL_RGB;
                    glTexImage2D(GL_TEXTURE_2D, 0, format, img.width, img.height, 0, format, GL_UNSIGNED_BYTE, img.image.data());
                    glGenerateMipmap(GL_TEXTURE_2D);
                    
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                    
                    return texID;
                };

                if (mat.pbrMetallicRoughness.baseColorTexture.index >= 0) {
                    starBaseColorTex = loadTexFromGLTF(mat.pbrMetallicRoughness.baseColorTexture.index);
                }
            }
        }
    }

    starIndexCount = static_cast<GLsizei>(indices.size());

    glGenVertexArrays(1, &starVAO);
    glBindVertexArray(starVAO);

    glGenBuffers(1, &starVBO);
    glBindBuffer(GL_ARRAY_BUFFER, starVBO);
    glBufferData(GL_ARRAY_BUFFER, positions.size() * sizeof(float), positions.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(0);

    glGenBuffers(1, &starNBO);
    glBindBuffer(GL_ARRAY_BUFFER, starNBO);
    glBufferData(GL_ARRAY_BUFFER, normals.size() * sizeof(float), normals.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(1);

    if (!uvs.empty()) {
        glGenBuffers(1, &starUVBO);
        glBindBuffer(GL_ARRAY_BUFFER, starUVBO);
        glBufferData(GL_ARRAY_BUFFER, uvs.size() * sizeof(float), uvs.data(), GL_STATIC_DRAW);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glEnableVertexAttribArray(2);
    }

    glGenBuffers(1, &starEBO);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, starEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

    glBindVertexArray(0);

    starModelLoaded = true;
}

void SceneBasic_Uniform::renderStarModel()
{
    if (!starModelLoaded) return;
    glBindVertexArray(starVAO);
    glDrawElements(GL_TRIANGLES, starIndexCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

void SceneBasic_Uniform::initScene()
{
    compile();
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    loadModel("media/model.glb");
    loadStarModel("media/gold_star.glb"); 
    createSphere(1.0f, 24, 12); 
    createFloorQuad();
    setupSkybox();
    setupFramebuffer();
    setupQuad();
    
    initParticleSystem();
    initGame();

    projection = glm::perspective(glm::radians(45.0f), (float)width / height, 0.1f, 100.0f);
}

void SceneBasic_Uniform::update(float t)
{
    // 计算 deltaTime
    deltaTime = t - lastTime;
    lastTime = t;
    angle = t;
    
    static bool spaceWasPressed = false;
    if (g_input.action && !spaceWasPressed) {
        if (gameState == GameState::START || gameState == GameState::GAMEOVER) {
            gameState = GameState::PLAYING;
            resetGame();
            std::cout << "Game Started! Health: " << player.health << endl;
        }
    }
    spaceWasPressed = g_input.action;
    
    updateGame(deltaTime);
    updateParticles(deltaTime);
}

void SceneBasic_Uniform::render()
{
    freeCameraMode = g_input.freeCameraMode;
    
    vec3 cameraPos;
    
    if (freeCameraMode) {
        cameraYaw += g_input.mouseDeltaX;
        cameraPitch += g_input.mouseDeltaY;

        if (cameraPitch > 89.0f) cameraPitch = 89.0f;
        if (cameraPitch < -89.0f) cameraPitch = -89.0f;
        
        cameraDistance -= g_input.scrollDelta * 2.0f;
        if (cameraDistance < 5.0f) cameraDistance = 5.0f;
        if (cameraDistance > 60.0f) cameraDistance = 60.0f;
        
        g_input.mouseDeltaX = 0.0f;
        g_input.mouseDeltaY = 0.0f;
        g_input.scrollDelta = 0.0f;

        float pitchRad = glm::radians(cameraPitch);
        float yawRad = glm::radians(cameraYaw);
        
        cameraPos.x = cameraDistance * cos(pitchRad) * sin(yawRad);
        cameraPos.y = cameraDistance * sin(pitchRad);
        cameraPos.z = cameraDistance * cos(pitchRad) * cos(yawRad);
        
        cameraTarget = vec3(0.0f, 0.0f, 0.0f);
        view = glm::lookAt(cameraPos, cameraTarget, vec3(0.0f, 1.0f, 0.0f));
    } else {

        cameraPos = vec3(0.0f, 18.0f, 18.0f);
        cameraTarget = vec3(0.0f, 0.0f, 0.0f);
        view = glm::lookAt(cameraPos, cameraTarget, vec3(0.0f, 1.0f, 0.0f));
        
        g_input.mouseDeltaX = 0.0f;
        g_input.mouseDeltaY = 0.0f;
        g_input.scrollDelta = 0.0f;
    }
    
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
 
    progBlinnPhong.use();
    progBlinnPhong.setUniform("view", view);
    progBlinnPhong.setUniform("projection", projection);
    progBlinnPhong.setUniform("viewPos", cameraPos);
    
    progBlinnPhong.setUniform("dirLight.on", true);
    progBlinnPhong.setUniform("dirLight.direction", vec3(0.2f, -0.8f, -0.5f));
    progBlinnPhong.setUniform("dirLight.ambient", vec3(0.4f));
    progBlinnPhong.setUniform("dirLight.diffuse", vec3(0.9f));
    progBlinnPhong.setUniform("dirLight.specular", vec3(0.3f));
    
    progBlinnPhong.setUniform("spotLight.on", false);

    progBlinnPhong.setUniform("hasBaseColor", false);
    progBlinnPhong.setUniform("hasNormalMap", false);
    
    {
        mat4 floorModel = mat4(1.0f);
        floorModel = glm::translate(floorModel, vec3(0.0f, -0.5f, 0.0f));
        progBlinnPhong.setUniform("model", floorModel);
        renderFloorQuad();
    }

    renderSkybox();

    progBlinnPhong.use();
    if (gameState == GameState::PLAYING || gameState == GameState::GAMEOVER) {
        mat4 playerModel = mat4(1.0f);
        playerModel = glm::translate(playerModel, player.position);
        playerModel = glm::scale(playerModel, vec3(0.5f)); 
        playerModel = glm::rotate(playerModel, glm::radians(-90.0f), vec3(1.0f, 0.0f, 0.0f));
        playerModel = glm::rotate(playerModel, glm::radians(180.0f), vec3(0.0f, 1.0f, 0.0f));
        
        // 无敌时间闪烁
        if (player.invincibleTime > 0.0f && fmod(player.invincibleTime * 10.0f, 1.0f) > 0.5f) {
            // 闪烁时跳过渲染
        } else {
            progBlinnPhong.setUniform("model", playerModel);
            progBlinnPhong.setUniform("hasBaseColor", baseColorTex != 0);
            progBlinnPhong.setUniform("hasNormalMap", normalMapTex != 0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, baseColorTex);
            progBlinnPhong.setUniform("baseColorMap", 0);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, normalMapTex);
            progBlinnPhong.setUniform("normalMap", 1);
            renderModel();
        }
    }

    progBlinnPhong.setUniform("hasBaseColor", false);
    progBlinnPhong.setUniform("hasNormalMap", false);
    
    for (const auto& m : meteors) {
        if (!m.active) continue;
        
        mat4 meteorModel = mat4(1.0f);
        meteorModel = glm::translate(meteorModel, m.position);
        meteorModel = glm::rotate(meteorModel, m.rotation, vec3(0.3f, 1.0f, 0.2f));
        meteorModel = glm::scale(meteorModel, vec3(m.radius));
        
        progBlinnPhong.setUniform("model", meteorModel);
        renderSphere();
    }

    if (gameState == GameState::PLAYING) {
        progBlinnPhong.setUniform("hasBaseColor", starBaseColorTex != 0);
        progBlinnPhong.setUniform("hasNormalMap", false);
        
        if (starBaseColorTex != 0) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, starBaseColorTex);
            progBlinnPhong.setUniform("baseColorMap", 0);
        }
        
        for (const auto& star : goldStars) {
            if (!star.active) continue;
            
            mat4 starModel = mat4(1.0f);
            starModel = glm::translate(starModel, star.position);
            starModel = glm::rotate(starModel, glm::radians(90.0f), vec3(1.0f, 0.0f, 0.0f)); 
            starModel = glm::rotate(starModel, star.rotation, vec3(0.0f, 0.0f, 1.0f));
            starModel = glm::scale(starModel, vec3(0.04f));  // 模型太大了，缩小到合适大小
            
            progBlinnPhong.setUniform("model", starModel);
            renderStarModel();
        }
    }

    renderParticles();

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);

    progPostProcess.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fboColorTex);
    progPostProcess.setUniform("screenTexture", 0);

    progPostProcess.setUniform("shakeIntensity", shakeIntensity);
    progPostProcess.setUniform("shakeTime", shakeTime);
    progPostProcess.setUniform("damageFlash", damageFlash);
    progPostProcess.setUniform("chromaticAber", chromaticAber);
    progPostProcess.setUniform("vignetteStrength", vignetteStrength);
    
    renderQuad();
    glEnable(GL_DEPTH_TEST);
}

void SceneBasic_Uniform::resize(int w, int h)
{
    width = w;
    height = h;
    glViewport(0, 0, w, h);
    projection = glm::perspective(glm::radians(45.0f), (float)w / h, 0.1f, 100.0f);

    if (fbo) {
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &fboColorTex);
        glDeleteRenderbuffers(1, &fboDepthRBO);
        setupFramebuffer();
    }
}


void SceneBasic_Uniform::initParticleSystem()
{
    particles.resize(MAX_PARTICLES);
    
    glGenVertexArrays(1, &particleVAO);
    glGenBuffers(1, &particleVBO);
    
    glBindVertexArray(particleVAO);
    glBindBuffer(GL_ARRAY_BUFFER, particleVBO);

    glBufferData(GL_ARRAY_BUFFER, MAX_PARTICLES * 8 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
    
    // position
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    // color
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    // size
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(7 * sizeof(float)));
    glEnableVertexAttribArray(2);
    
    glBindVertexArray(0);
}

Particle* SceneBasic_Uniform::findInactiveParticle()
{
    for (auto& p : particles) {
        if (!p.active) return &p;
    }
    return nullptr;
}

void SceneBasic_Uniform::updateParticles(float dt)
{
    for (auto& p : particles) {
        if (!p.active) continue;
        
        p.position += p.velocity * dt;
        p.life -= dt;
        
        if (p.life > 0) {
            p.color.a = p.life;
        } else {
            p.active = false;
        }
    }
}

void SceneBasic_Uniform::renderParticles()
{
    vector<float> particleData;
    int activeCount = 0;
    
    for (const auto& p : particles) {
        if (!p.active) continue;
        
        particleData.push_back(p.position.x);
        particleData.push_back(p.position.y);
        particleData.push_back(p.position.z);
        particleData.push_back(p.color.r);
        particleData.push_back(p.color.g);
        particleData.push_back(p.color.b);
        particleData.push_back(p.color.a);
        particleData.push_back(p.size);
        activeCount++;
    }
    
    if (activeCount == 0) return;
    
    glBindBuffer(GL_ARRAY_BUFFER, particleVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, particleData.size() * sizeof(float), particleData.data());
    glEnable(GL_PROGRAM_POINT_SIZE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);
    
    progParticle.use();
    progParticle.setUniform("view", view);
    progParticle.setUniform("projection", projection);
    
    glBindVertexArray(particleVAO);
    glDrawArrays(GL_POINTS, 0, activeCount);
    glBindVertexArray(0);
    
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);
    glDisable(GL_PROGRAM_POINT_SIZE);
}

void SceneBasic_Uniform::emitTrailParticles(const glm::vec3& position, const glm::vec3& direction)
{
    for (int i = 0; i < 3; i++) {
        Particle* p = findInactiveParticle();
        if (!p) return;
        
        p->active = true;
        p->position = position;
        
        // 速度：逆向 + 随机扰动
        float rx = ((float)rand() / RAND_MAX - 0.5f) * 1.5f;
        float ry = ((float)rand() / RAND_MAX - 0.5f) * 1.5f;
        float rz = ((float)rand() / RAND_MAX - 0.5f) * 1.5f;
        p->velocity = -direction * 1.5f + vec3(rx, ry, rz);
        
        // 颜色
        float colorVar = (float)rand() / RAND_MAX;
        p->color = glm::vec4(1.0f, 0.3f + colorVar * 0.4f, 0.1f, 1.0f);
        
        // 尾部火焰效果
        p->size = 8.0f + (float)rand() / RAND_MAX * 6.0f; 
        p->life = 0.25f + (float)rand() / RAND_MAX * 0.2f;
    }
}

void SceneBasic_Uniform::emitExplosion(const glm::vec3& position)
{
    for (int i = 0; i < 80; i++) {
        Particle* p = findInactiveParticle();
        if (!p) return;
        
        p->active = true;
        p->position = position;
        
        float theta = ((float)rand() / RAND_MAX) * 6.28318f;
        float phi = ((float)rand() / RAND_MAX) * 3.14159f;
        float speed = 3.0f + (float)rand() / RAND_MAX * 5.0f;
        
        p->velocity = vec3(
            sin(phi) * cos(theta),
            cos(phi),
            sin(phi) * sin(theta)
        ) * speed;
        
        p->color = glm::vec4(1.0f, 0.9f, 0.6f, 1.0f);
        p->size = 20.0f + (float)rand() / RAND_MAX * 20.0f;
        p->life = 0.5f + (float)rand() / RAND_MAX * 0.5f;
    }
}

void SceneBasic_Uniform::initGame()
{
    gameState = GameState::START;
    resetGame();
    std::cout << "=== Meteor Dodge Game ===" << endl;
    std::cout << "Press SPACE to start!" << endl;
    std::cout << "Use WASD to move, avoid meteors!" << endl;
}

void SceneBasic_Uniform::resetGame()
{
    player.position = vec3(0.0f, 0.0f, 0.0f);
    player.velocity = vec3(0.0f);
    player.health = 3;
    player.invincibleTime = 0.0f;
    
    meteors.clear();
    goldStars.clear();
    
    for (auto& p : particles) {
        p.active = false;
    }
    
    score = 0.0f;
    gameTime = 0.0f;
    spawnTimer = 0.0f;
    starSpawnTimer = 0.0f;
    
    shakeIntensity = 0.0f;
    damageFlash = 0.0f;
    chromaticAber = 0.0f;
}

void SceneBasic_Uniform::updateGame(float dt)
{
    if (gameState != GameState::PLAYING) return;
    
    gameTime += dt;
    score += dt * 10.0f;
    
    updatePlayer(dt);
    updateMeteors(dt);
    updateGoldStars(dt);
    checkCollisions();
    checkStarCollisions();
    updatePostProcessEffects(dt);
    
    if (player.health <= 0) {
        gameState = GameState::GAMEOVER;
        std::cout << "=== GAME OVER ===" << endl;
        std::cout << "Final Score: " << (int)score << endl;
        std::cout << "Press SPACE to restart!" << endl;
    }
}

void SceneBasic_Uniform::updatePlayer(float dt)
{
    const float PLAYER_SPEED = 10.0f;
    const float BOUNDS_X = 10.0f;
    const float BOUNDS_Z = 8.0f;
    
    vec3 moveDir(0.0f);
    
    if (g_input.moveForward) moveDir.z -= 1.0f;  
    if (g_input.moveBackward) moveDir.z += 1.0f; 
    if (g_input.moveLeft) moveDir.x -= 1.0f; 
    if (g_input.moveRight) moveDir.x += 1.0f;
    
    if (glm::length(moveDir) > 0.0f) {
        moveDir = glm::normalize(moveDir);
    }
    
    player.position += moveDir * PLAYER_SPEED * dt;
    player.position.y = 0.0f;  
    player.position.x = glm::clamp(player.position.x, -BOUNDS_X, BOUNDS_X);
    player.position.z = glm::clamp(player.position.z, -BOUNDS_Z, BOUNDS_Z);
    
    if (player.invincibleTime > 0.0f) {
        player.invincibleTime -= dt;
    }
}

void SceneBasic_Uniform::spawnMeteor()
{
    Meteor m;
    m.active = true;
    
    m.position.x = ((float)rand() / RAND_MAX - 0.5f) * 18.0f;
    m.position.y = 20.0f + (float)rand() / RAND_MAX * 10.0f; 
    m.position.z = ((float)rand() / RAND_MAX - 0.5f) * 14.0f;
    
    m.radius = 0.4f + (float)rand() / RAND_MAX * 0.8f;
    
    float baseSpeed = 6.0f + gameTime * 0.15f;
    float driftX = ((float)rand() / RAND_MAX - 0.5f) * 2.0f;
    float driftZ = ((float)rand() / RAND_MAX - 0.5f) * 2.0f;
    m.velocity = vec3(driftX, -baseSpeed, driftZ); 
    
    m.rotation = (float)rand() / RAND_MAX * 6.28f;
    
    meteors.push_back(m);
}

void SceneBasic_Uniform::updateMeteors(float dt)
{
    float spawnInterval = (glm::max)(0.4f, 1.2f - gameTime * 0.02f);
    spawnTimer += dt;
    if (spawnTimer >= spawnInterval) {
        spawnMeteor();
        spawnTimer = 0.0f;
    }
    
    for (auto& m : meteors) {
        if (!m.active) continue;
        
        m.position += m.velocity * dt;
        m.rotation += dt * 3.0f;
        
        if (rand() % 4 == 0) {
            emitTrailParticles(m.position, glm::normalize(m.velocity));
        }

        if (m.position.y < -2.0f) {
            m.active = false;
        }
    }
    
    meteors.erase(
        std::remove_if(meteors.begin(), meteors.end(), 
            [](const Meteor& m) { return !m.active; }),
        meteors.end()
    );
}

bool SceneBasic_Uniform::sphereCollision(const glm::vec3& p1, float r1, 
                                          const glm::vec3& p2, float r2)
{
    float dist = glm::length(p1 - p2);
    return dist < (r1 + r2);
}

void SceneBasic_Uniform::checkCollisions()
{
    if (player.invincibleTime > 0.0f) return;
    
    for (auto& m : meteors) {
        if (!m.active) continue;
        
        if (sphereCollision(player.position, player.radius, m.position, m.radius)) {
            player.health--;
            player.invincibleTime = 1.5f;
            
            m.active = false;
            
            emitExplosion(m.position);
            
            shakeIntensity = 1.0f;
            damageFlash = 1.0f;
            chromaticAber = 1.0f;
            
            std::cout << "HIT! Health: " << player.health << " Score: " << (int)score << endl;
            
            break;
        }
    }
}

void SceneBasic_Uniform::updatePostProcessEffects(float dt)
{
    if (shakeIntensity > 0.0f) {
        shakeIntensity -= dt * 3.0f;
        if (shakeIntensity < 0.0f) shakeIntensity = 0.0f;
        shakeTime += dt;
    }
    
    if (damageFlash > 0.0f) {
        damageFlash -= dt * 5.0f;
        if (damageFlash < 0.0f) damageFlash = 0.0f;
    }
    
    if (chromaticAber > 0.0f) {
        chromaticAber -= dt * 2.0f;
        if (chromaticAber < 0.0f) chromaticAber = 0.0f;
    }
}


void SceneBasic_Uniform::spawnGoldStar()
{
    GoldStar star;
    star.active = true;
   
    star.position.x = ((float)rand() / RAND_MAX - 0.5f) * 16.0f; 
    star.position.y = 0.5f; 
    star.position.z = ((float)rand() / RAND_MAX - 0.5f) * 12.0f;
    
    star.radius = 0.6f;
    star.rotation = 0.0f;
    star.lifetime = 8.0f;
    
    goldStars.push_back(star);
}

void SceneBasic_Uniform::updateGoldStars(float dt)
{
    const float STAR_SPAWN_INTERVAL = 5.0f + (float)rand() / RAND_MAX * 3.0f;
    starSpawnTimer += dt;
    
    int activeStars = 0;
    for (const auto& s : goldStars) {
        if (s.active) activeStars++;
    }
    
    if (starSpawnTimer >= STAR_SPAWN_INTERVAL && activeStars < 2) {
        spawnGoldStar();
        starSpawnTimer = 0.0f;
    }
    
    for (auto& star : goldStars) {
        if (!star.active) continue;
      
        star.rotation += dt * 3.0f;
        star.lifetime -= dt;
        if (star.lifetime <= 0.0f) {
            star.active = false;
        }
    }
    
    goldStars.erase(
        std::remove_if(goldStars.begin(), goldStars.end(),
            [](const GoldStar& s) { return !s.active; }),
        goldStars.end()
    );
}

void SceneBasic_Uniform::checkStarCollisions()
{
    for (auto& star : goldStars) {
        if (!star.active) continue;
        
        if (sphereCollision(player.position, player.radius, star.position, star.radius)) {
            star.active = false;
            score += 50.0f;
            emitStarCollectEffect(star.position);
        }
    }
}

void SceneBasic_Uniform::emitStarCollectEffect(const glm::vec3& position)
{
    for (int i = 0; i < 40; i++) {
        Particle* p = findInactiveParticle();
        if (!p) return;
        
        p->active = true;
        p->position = position;

        float theta = ((float)rand() / RAND_MAX) * 6.28318f;
        float phi = ((float)rand() / RAND_MAX) * 3.14159f;
        float speed = 2.0f + (float)rand() / RAND_MAX * 3.0f;
        
        p->velocity = vec3(
            sin(phi) * cos(theta),
            cos(phi) * 0.5f + 0.5f, 
            sin(phi) * sin(theta)
        ) * speed;
        
        float colorVar = 0.8f + (float)rand() / RAND_MAX * 0.2f;
        p->color = glm::vec4(1.0f, 0.85f * colorVar, 0.2f, 1.0f);
        p->size = 10.0f + (float)rand() / RAND_MAX * 10.0f;
        p->life = 0.6f + (float)rand() / RAND_MAX * 0.4f;
    }
}
