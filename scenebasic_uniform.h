#ifndef SCENEBASIC_UNIFORM_H
#define SCENEBASIC_UNIFORM_H

#include "helper/scene.h"

#define ENABLE_OPENGL
#include <glad/glad.h>
#include "helper/glslprogram.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vector>
#include <string>

enum class GameState {
    START,
    PLAYING,
    GAMEOVER
};

struct Particle {
    glm::vec3 position;
    glm::vec3 velocity;
    glm::vec4 color;
    float size;
    float life;
    bool active;
    
    Particle() : position(0.0f), velocity(0.0f), color(1.0f), 
                 size(1.0f), life(0.0f), active(false) {}
};

struct Player {
    glm::vec3 position;
    glm::vec3 velocity;
    float radius;
    int health;
    float invincibleTime;
    
    Player() : position(0.0f), velocity(0.0f), radius(0.5f), 
               health(3), invincibleTime(0.0f) {}
};

struct Meteor {
    glm::vec3 position;
    glm::vec3 velocity;
    float radius;
    float rotation;
    bool active;
    
    Meteor() : position(0.0f), velocity(0.0f), radius(0.5f), 
               rotation(0.0f), active(false) {}
};

struct GoldStar {
    glm::vec3 position;
    float radius;
    float rotation;
    bool active;
    float lifetime; 
    
    GoldStar() : position(0.0f), radius(0.6f), rotation(0.0f), 
                 active(false), lifetime(0.0f) {}
};

class SceneBasic_Uniform : public Scene
{
private:
    GLuint vaoHandle;
    float angle;

    GLSLProgram progBlinnPhong;
    GLSLProgram progSkybox;
    GLSLProgram progPostProcess;
    GLSLProgram progParticle;

    GLuint modelVAO;
    GLuint modelVBO, modelNBO, modelEBO;
    GLuint modelUVBO, modelTangentBO;
    GLsizei modelIndexCount;
    bool modelLoaded;

    GLuint baseColorTex;
    GLuint normalMapTex;

    GLuint starVAO;
    GLuint starVBO, starNBO, starEBO;
    GLuint starUVBO;
    GLsizei starIndexCount;
    bool starModelLoaded;
    GLuint starBaseColorTex;

    GLuint skyboxVAO, skyboxVBO;
    GLuint cubemapTexture;

    GLuint fbo;
    GLuint fboColorTex;
    GLuint fboDepthRBO;
    GLuint quadVAO, quadVBO;

    GLuint sphereVAO, sphereVBO, sphereEBO;
    GLsizei sphereIndexCount;

    GLuint floorVAO, floorVBO;

    static const int MAX_PARTICLES = 5000;
    std::vector<Particle> particles;
    GLuint particleVAO, particleVBO;

    GameState gameState;
    Player player;
    std::vector<Meteor> meteors;
    std::vector<GoldStar> goldStars; 
    float score;
    float gameTime;
    float spawnTimer;
    float starSpawnTimer; 
    float lastTime;
    float deltaTime;

    float shakeIntensity;
    float shakeTime;
    float damageFlash;
    float chromaticAber;
    float vignetteStrength;

    bool freeCameraMode;   
    float cameraYaw;     
    float cameraPitch; 
    float cameraDistance;  
    glm::vec3 cameraTarget; 

    void compile();
    void loadModel(const std::string& path);
    void loadModel(const std::string& path, GLuint& vao, GLuint& vbo, GLuint& nbo, 
                   GLuint& ebo, GLuint& uvbo, GLsizei& indexCount, bool& loaded,
                   GLuint& baseTex, GLuint* normalTex = nullptr, GLuint* tangentBO = nullptr);
    void createSphere(float radius, int sectors, int stacks);
    GLuint loadCubemap(const std::vector<std::string>& faces);
    void setupSkybox();
    void setupFramebuffer();
    void setupQuad();
    void renderModel();
    void renderSphere();
    void renderSkybox();
    void renderQuad();
    void createFloorQuad();
    void renderFloorQuad();

    void initParticleSystem();
    void updateParticles(float deltaTime);
    void renderParticles();
    void emitTrailParticles(const glm::vec3& position, const glm::vec3& direction);
    void emitExplosion(const glm::vec3& position);
    Particle* findInactiveParticle();

    void initGame();
    void resetGame();
    void updateGame(float deltaTime);
    void updatePlayer(float deltaTime);
    void updateMeteors(float deltaTime);
    void spawnMeteor();
    void checkCollisions();
    bool sphereCollision(const glm::vec3& p1, float r1, const glm::vec3& p2, float r2);
    void updatePostProcessEffects(float deltaTime);
    
    void loadStarModel(const std::string& path);
    void spawnGoldStar();
    void updateGoldStars(float deltaTime);
    void checkStarCollisions();
    void emitStarCollectEffect(const glm::vec3& position);
    void renderStarModel();

public:
    SceneBasic_Uniform();

    void initScene();
    void update( float t );
    void render();
    void resize(int, int);
};

#endif // SCENEBASIC_UNIFORM_H