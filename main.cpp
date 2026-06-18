#include <iostream>
#include <vector>
#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <ctime>
#include <string>
#include <array>
#include <unordered_map>
#include <glad/glad.h>
#include <GLFW/glfw3.h>

const unsigned int SCREEN_WIDTH = 800;
const unsigned int SCREEN_HEIGHT = 600;

// Shader source code (simplified for 2D drawing)
const char* vertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec3 aColor;

out vec3 Color;

uniform mat4 projection;

void main() {
    gl_Position = projection * vec4(aPos, 0.0, 1.0);
    Color = aColor;
}
)";

const char* fragmentShaderSource = R"(
#version 330 core
in vec3 Color;
out vec4 FragColor;

void main() {
    FragColor = vec4(Color, 1.0);
}
)";

// Player structure
struct Player {
    float x, y;
    float width, height;
    float speed;

    Player() : x(SCREEN_WIDTH/2), y(50), width(22), height(28), speed(5.0f) {}
};

// Bullet structure
struct Bullet {
    float x, y;
    float width, height;
    float speed;
    bool active;

    Bullet(float startX, float startY) : x(startX), y(startY), width(4), height(14),
                                          speed(9.0f), active(true) {}
};

// Enemy types so the screen isn't a wall of identical red squares
enum EnemyType { ENEMY_GRUNT, ENEMY_FAST, ENEMY_TANK };

// Enemy structure
struct Enemy {
    float x, y;
    float width, height;
    float speed;
    bool active;
    float r, g, b;
    EnemyType type;

    Enemy(float startX, float startY) {
        x = startX;
        y = startY;
        active = true;
        type = (EnemyType)(rand() % 3);

        switch (type) {
            case ENEMY_GRUNT:
                width = 22; height = 22;
                speed = 1.4f + (rand() % 100) / 100.0f;
                r = 1.0f; g = 0.25f; b = 0.40f; // hot pink/red
                break;
            case ENEMY_FAST:
                width = 14; height = 14;
                speed = 3.0f + (rand() % 100) / 100.0f;
                r = 1.0f; g = 0.65f; b = 0.10f; // orange
                break;
            case ENEMY_TANK:
                width = 32; height = 32;
                speed = 0.9f;
                r = 0.70f; g = 0.20f; b = 1.0f; // purple
                break;
        }
    }
};

// Small explosion / impact particle
struct Particle {
    float x, y;
    float vx, vy;
    float life; // 1.0 -> 0.0
    float r, g, b;
};

// Background star
struct Star {
    float x, y;
    float size;
    float brightness;
    float twinkleSpeed;
};

// Game objects
Player player;
std::vector<Bullet> bullets;
std::vector<Enemy> enemies;
std::vector<Particle> particles;
std::vector<Star> stars;
int score = 0;
int lives = 3;
int spawnCounter = 0;
bool gameOver = false;
float gameTime = 0.0f;

// OpenGL objects
unsigned int VAO, VBO;
unsigned int shaderProgram;
unsigned int projectionLoc;

// Function to compile shaders
unsigned int compileShader(unsigned int type, const char* source) {
    unsigned int shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);

    int success;
    char infoLog[512];
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        glGetShaderInfoLog(shader, 512, NULL, infoLog);
        std::cout << "Shader compilation error: " << infoLog << std::endl;
    }
    return shader;
}

// Initialize OpenGL shaders
void initShaders() {
    unsigned int vertexShader = compileShader(GL_VERTEX_SHADER, vertexShaderSource);
    unsigned int fragmentShader = compileShader(GL_FRAGMENT_SHADER, fragmentShaderSource);

    shaderProgram = glCreateProgram();
    glAttachShader(shaderProgram, vertexShader);
    glAttachShader(shaderProgram, fragmentShader);
    glLinkProgram(shaderProgram);

    int success;
    char infoLog[512];
    glGetProgramiv(shaderProgram, GL_LINK_STATUS, &success);
    if (!success) {
        glGetProgramInfoLog(shaderProgram, 512, NULL, infoLog);
        std::cout << "Shader linking error: " << infoLog << std::endl;
    }

    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    projectionLoc = glGetUniformLocation(shaderProgram, "projection");
}

// ---------------------------------------------------------------------
// FIX: Set up orthographic projection matrix
//
// glUniformMatrix4fv(..., GL_FALSE, data) expects `data` to already be in
// COLUMN-MAJOR order (column 0 first, then column 1, etc). The original
// code wrote the matrix out ROW-by-ROW, which means GLSL ended up reading
// a transposed matrix. That moved the translation terms into the W row
// instead of the last column, so every vertex's `w` component became
// roughly `-x - y + 1`. After the perspective divide, all geometry
// collapsed to a near-invisible point at the center of the screen -
// which is why only the background clear color (dark navy) was visible.
//
// Writing the array column-by-column fixes this.
// ---------------------------------------------------------------------
void setOrthoProjection() {
    float left = 0;
    float right = SCREEN_WIDTH;
    float bottom = 0;
    float top = SCREEN_HEIGHT;
    float nearZ = -1.0f;
    float farZ = 1.0f;

    float orthoMatrix[16] = {
        2.0f/(right-left), 0, 0, 0,
        0, 2.0f/(top-bottom), 0, 0,
        0, 0, -2.0f/(farZ-nearZ), 0,
        -(right+left)/(right-left), -(top+bottom)/(top-bottom), -(farZ+nearZ)/(farZ-nearZ), 1
    };

    glUseProgram(shaderProgram);
    glUniformMatrix4fv(projectionLoc, 1, GL_FALSE, orthoMatrix);
}

// Draw a quad with an independent color per corner (lets us do gradients)
// Corner order: bottom-left, bottom-right, top-right, top-left
void drawQuad(float x, float y, float width, float height,
              float r1, float g1, float b1,
              float r2, float g2, float b2,
              float r3, float g3, float b3,
              float r4, float g4, float b4) {
    float vertices[] = {
        x - width/2, y - height/2, r1, g1, b1,
        x + width/2, y - height/2, r2, g2, b2,
        x + width/2, y + height/2, r3, g3, b3,
        x - width/2, y + height/2, r4, g4, b4
    };

    unsigned int indices[] = {
        0, 1, 2,
        2, 3, 0
    };

    unsigned int VAOq, VBOq, EBO;
    glGenVertexArrays(1, &VAOq);
    glGenBuffers(1, &VBOq);
    glGenBuffers(1, &EBO);

    glBindVertexArray(VAOq);
    glBindBuffer(GL_ARRAY_BUFFER, VBOq);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_DYNAMIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);

    glDeleteVertexArrays(1, &VAOq);
    glDeleteBuffers(1, &VBOq);
    glDeleteBuffers(1, &EBO);
}

// Draw a solid-color rectangle
void drawRect(float x, float y, float width, float height, float r, float g, float b) {
    drawQuad(x, y, width, height,
             r, g, b,
             r, g, b,
             r, g, b,
             r, g, b);
}

// Draw a triangle with a gradient from tip to base (used for the player ship)
void drawTriangleGradient(float x, float y, float size,
                           float rTip, float gTip, float bTip,
                           float rBase, float gBase, float bBase) {
    float vertices[] = {
        // positions              // colors
        x, y + size/2,            rTip,  gTip,  bTip,
        x - size/2, y - size/2,   rBase, gBase, bBase,
        x + size/2, y - size/2,   rBase, gBase, bBase
    };

    unsigned int VAOtri, VBOtri;
    glGenVertexArrays(1, &VAOtri);
    glGenBuffers(1, &VBOtri);

    glBindVertexArray(VAOtri);
    glBindBuffer(GL_ARRAY_BUFFER, VBOtri);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_DYNAMIC_DRAW);

    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glDrawArrays(GL_TRIANGLES, 0, 3);

    glDeleteVertexArrays(1, &VAOtri);
    glDeleteBuffers(1, &VBOtri);
}

// ---------------------------------------------------------------------
// Simple 5x7 pixel font for on-screen text (score, GAME OVER, etc.)
// '#' = filled pixel, '.' = empty pixel. Only the characters we need
// are defined; unknown characters are simply skipped.
// ---------------------------------------------------------------------
const std::unordered_map<char, std::array<const char*, 7>> FONT_5X7 = {
    {'0', {".###.","#...#","#...#","#...#","#...#","#...#",".###."}},
    {'1', {"..#..",".##..","..#..","..#..","..#..","..#..",".###."}},
    {'2', {".###.","#...#","....#","..##.",".#...","#....","#####"}},
    {'3', {".###.","#...#","....#","..##.","....#","#...#",".###."}},
    {'4', {"#...#","#...#","#...#","#####","....#","....#","....#"}},
    {'5', {"#####","#....","####.","....#","....#","#...#",".###."}},
    {'6', {".###.","#....","#....","####.","#...#","#...#",".###."}},
    {'7', {"#####","....#","...#.","..#..",".#...",".#...",".#..."}},
    {'8', {".###.","#...#","#...#",".###.","#...#","#...#",".###."}},
    {'9', {".###.","#...#","#...#",".####","....#","....#",".###."}},
    {'A', {".###.","#...#","#...#","#####","#...#","#...#","#...#"}},
    {'C', {".###.","#...#","#....","#....","#....","#...#",".###."}},
    {'E', {"#####","#....","#....","####.","#....","#....","#####"}},
    {'G', {".###.","#...#","#....","#.###","#...#","#...#",".###."}},
    {'M', {"#...#","##.##","#.#.#","#.#.#","#...#","#...#","#...#"}},
    {'O', {".###.","#...#","#...#","#...#","#...#","#...#",".###."}},
    {'P', {"####.","#...#","#...#","####.","#....","#....","#...."}},
    {'R', {"####.","#...#","#...#","####.","#.#..","#..#.","#...#"}},
    {'S', {".####","#....","#....",".###.","....#","....#","####."}},
    {'T', {"#####","..#..","..#..","..#..","..#..","..#..","..#.."}},
    {'V', {"#...#","#...#","#...#","#...#","#...#",".#.#.","..#.."}},
    {':', {".....","..#..",".....",".....",".....","..#..","....."}},
    {' ', {".....",".....",".....",".....",".....",".....","....."}},
};

// Draw a single character. (x, y) is the TOP-LEFT corner of the character
// cell in world coordinates (y increases upward, same as the game world).
void drawChar(char c, float x, float y, float pixelSize, float r, float g, float b) {
    auto it = FONT_5X7.find(c);
    if (it == FONT_5X7.end()) return; // skip unsupported characters

    const auto& rows = it->second;
    for (int row = 0; row < 7; row++) {
        for (int col = 0; col < 5; col++) {
            if (rows[row][col] == '#') {
                float px = x + col * pixelSize + pixelSize / 2.0f;
                float py = y - row * pixelSize - pixelSize / 2.0f;
                drawRect(px, py, pixelSize, pixelSize, r, g, b);
            }
        }
    }
}

// Draw a left-aligned string. (x, y) is the top-left corner of the text.
void drawText(const std::string& text, float x, float y, float pixelSize, float r, float g, float b) {
    float cursorX = x;
    for (char c : text) {
        drawChar(c, cursorX, y, pixelSize, r, g, b);
        cursorX += pixelSize * 6.0f; // 5px glyph + 1px spacing
    }
}

// Returns the pixel width of a string drawn with drawText (handy for centering)
float textWidth(const std::string& text, float pixelSize) {
    return text.size() * pixelSize * 6.0f;
}

// ---------------------------------------------------------------------
// Background, starfield, particles, HUD
// ---------------------------------------------------------------------

void generateStars(int count) {
    stars.clear();
    for (int i = 0; i < count; i++) {
        Star s;
        s.x = (float)(rand() % SCREEN_WIDTH);
        s.y = (float)(rand() % SCREEN_HEIGHT);
        s.size = 1.0f + (rand() % 3);
        s.brightness = 0.35f + (rand() % 65) / 100.0f;
        s.twinkleSpeed = 1.0f + (rand() % 300) / 100.0f;
        stars.push_back(s);
    }
}

void drawBackground() {
    // Deep-space gradient: indigo/purple at the bottom, deep blue at the top
    drawQuad(SCREEN_WIDTH / 2.0f, SCREEN_HEIGHT / 2.0f, (float)SCREEN_WIDTH, (float)SCREEN_HEIGHT,
             0.05f, 0.02f, 0.12f,   // bottom-left
             0.05f, 0.02f, 0.12f,   // bottom-right
             0.02f, 0.06f, 0.22f,   // top-right
             0.02f, 0.06f, 0.22f);  // top-left
}

void drawStars() {
    for (auto& s : stars) {
        float twinkle = 0.55f + 0.45f * std::sin(gameTime * s.twinkleSpeed + s.x);
        float b = std::max(0.15f, s.brightness * twinkle);
        drawRect(s.x, s.y, s.size, s.size, b, b, b * 1.05f);
    }
}

void spawnExplosion(float x, float y, float r, float g, float b, int count) {
    for (int i = 0; i < count; i++) {
        Particle p;
        p.x = x;
        p.y = y;
        float angle = (rand() % 360) * 3.14159265f / 180.0f;
        float speed = 1.0f + (rand() % 300) / 100.0f;
        p.vx = std::cos(angle) * speed;
        p.vy = std::sin(angle) * speed;
        p.life = 1.0f;
        p.r = r; p.g = g; p.b = b;
        particles.push_back(p);
    }
}

void updateParticles() {
    for (auto& p : particles) {
        p.x += p.vx;
        p.y += p.vy;
        p.vx *= 0.96f;
        p.vy *= 0.96f;
        p.life -= 0.035f;
    }

    particles.erase(std::remove_if(particles.begin(), particles.end(),
        [](const Particle& p) { return p.life <= 0.0f; }), particles.end());
}

void drawParticles() {
    for (auto& p : particles) {
        float size = std::max(1.0f, 7.0f * p.life);
        // Fade toward background color as the particle dies
        float r = p.r * p.life + 0.05f * (1.0f - p.life);
        float g = p.g * p.life + 0.02f * (1.0f - p.life);
        float b = p.b * p.life + 0.12f * (1.0f - p.life);
        drawRect(p.x, p.y, size, size, r, g, b);
    }
}

// Lives shown as small glowing ship icons, score shown as a colorful growing bar
void drawHUD() {
    for (int i = 0; i < lives; i++) {
        drawTriangleGradient(30.0f + i * 28.0f, SCREEN_HEIGHT - 22.0f, 16.0f,
                              0.6f, 1.0f, 1.0f,
                              0.1f, 0.35f, 0.95f);
    }

    float maxBar = 220.0f;
    float barWidth = std::min((float)score, 2000.0f) / 2000.0f * maxBar;
    if (barWidth > 1.0f) {
        drawQuad(SCREEN_WIDTH - 20.0f - barWidth / 2.0f, SCREEN_HEIGHT - 18.0f, barWidth, 10.0f,
                 1.0f, 0.85f, 0.20f,  // left - gold
                 1.0f, 0.85f, 0.20f,
                 0.25f, 1.0f, 0.55f,  // right - green
                 0.25f, 1.0f, 0.55f);
    }
}

void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
    glViewport(0, 0, width, height);
}

void processInput(GLFWwindow* window) {
    if (gameOver) {
        // Press R to restart
        if (glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS) {
            // Reset game state
            player = Player();
            bullets.clear();
            enemies.clear();
            particles.clear();
            score = 0;
            lives = 3;
            spawnCounter = 0;
            gameTime = 0.0f;
            gameOver = false;
            std::cout << "\n=== GAME RESTARTED ===" << std::endl;
            std::cout << "Score: 0" << std::flush;
        }
        return;
    }

    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS && player.x - player.width/2 > 0)
        player.x -= player.speed;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS && player.x + player.width/2 < SCREEN_WIDTH)
        player.x += player.speed;

    static bool spacePressed = false;
    if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS && !spacePressed) {
        bullets.push_back(Bullet(player.x, player.y + player.height/2));
        spacePressed = true;
    } else if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_RELEASE) {
        spacePressed = false;
    }

    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);
}

void updateGame() {
    gameTime += 0.016f; // ~60fps worth of "elapsed time" for star twinkle / effects

    updateParticles();

    if (gameOver) return;

    // Update bullets
    for (auto& bullet : bullets) {
        bullet.y += bullet.speed;
        if (bullet.y - bullet.height/2 > SCREEN_HEIGHT)
            bullet.active = false;
    }

    bullets.erase(std::remove_if(bullets.begin(), bullets.end(),
        [](const Bullet& b) { return !b.active; }), bullets.end());

    // Update enemies
    for (auto& enemy : enemies) {
        enemy.y -= enemy.speed;
        if (enemy.y + enemy.height/2 < 0)
            enemy.active = false;
    }

    // Bullet vs enemy collision -> colorful explosion using the enemy's own color
    for (auto& bullet : bullets) {
        for (auto& enemy : enemies) {
            if (enemy.active && bullet.active) {
                if (std::abs(bullet.x - enemy.x) < (bullet.width + enemy.width)/2 &&
                    std::abs(bullet.y - enemy.y) < (bullet.height + enemy.height)/2) {
                    bullet.active = false;
                    enemy.active = false;
                    score += 10;
                    spawnExplosion(enemy.x, enemy.y, enemy.r, enemy.g, enemy.b, 14);
                }
            }
        }
    }

    enemies.erase(std::remove_if(enemies.begin(), enemies.end(),
        [](const Enemy& e) { return !e.active; }), enemies.end());

    // Spawn enemies (but not too many at once)
    spawnCounter++;
    if (spawnCounter > 40 && enemies.size() < 8) {  // Limit max enemies
        float randX = (float)(rand() % (SCREEN_WIDTH - 60) + 30);
        enemies.push_back(Enemy(randX, SCREEN_HEIGHT - 30)); // Spawn near top
        spawnCounter = 0;
    }

    // Player collision -> lose a life, big explosion; game over only when out of lives
    for (auto& enemy : enemies) {
        if (enemy.active) {
            if (std::abs(player.x - enemy.x) < (player.width + enemy.width)/2 &&
                std::abs(player.y - enemy.y) < (player.height + enemy.height)/2) {

                enemy.active = false;
                spawnExplosion(player.x, player.y, 1.0f, 0.8f, 0.25f, 24);
                lives--;

                if (lives <= 0) {
                    gameOver = true;
                    std::cout << "\n\n========== GAME OVER! ==========" << std::endl;
                    std::cout << "Final Score: " << score << std::endl;
                    std::cout << "Press R to restart or ESC to quit" << std::endl;
                    std::cout << "==================================" << std::endl;
                } else {
                    std::cout << "\nHit! Lives remaining: " << lives << std::endl;
                }
            }
        }
    }

    enemies.erase(std::remove_if(enemies.begin(), enemies.end(),
        [](const Enemy& e) { return !e.active; }), enemies.end());
}

void render() {
    glClear(GL_COLOR_BUFFER_BIT);

    glUseProgram(shaderProgram);
    setOrthoProjection();

    // Painter's order: background gradient -> stars -> particles -> bullets -> enemies -> player -> HUD
    drawBackground();
    drawStars();
    drawParticles();

    // Draw bullets (glowing yellow-to-orange gradient)
    for (auto& bullet : bullets) {
        drawQuad(bullet.x, bullet.y, bullet.width, bullet.height,
                 1.0f, 0.95f, 0.30f,
                 1.0f, 0.95f, 0.30f,
                 1.0f, 0.45f, 0.10f,
                 1.0f, 0.45f, 0.10f);
    }

    // Draw enemies, each in its own type color
    for (auto& enemy : enemies) {
        drawRect(enemy.x, enemy.y, enemy.width, enemy.height, enemy.r, enemy.g, enemy.b);
    }

    // Draw player (cyan-to-blue gradient ship with a small cockpit) - only if game not over
    if (!gameOver) {
        drawTriangleGradient(player.x, player.y, player.height,
                              0.65f, 1.0f, 1.0f,   // glowing cyan tip
                              0.10f, 0.30f, 0.95f); // deep blue base
        drawRect(player.x, player.y - 3, 6, 6, 1.0f, 1.0f, 0.6f); // cockpit glow

        // Live score - NOW ON TOP RIGHT OF SCREEN with medium font (pixelSize 6.0f)
        std::string scoreText = "SCORE: " + std::to_string(score);
        float scoreSize = 6.0f; // Medium font size
        float scoreX = SCREEN_WIDTH - textWidth(scoreText, scoreSize) - 20.0f; // Right-aligned with padding
        drawText(scoreText, scoreX, SCREEN_HEIGHT - 15.0f, scoreSize, 1.0f, 1.0f, 1.0f);
    } else {
        // Dark translucent-style panel behind the game over text
        drawQuad(SCREEN_WIDTH/2.0f, SCREEN_HEIGHT/2.0f, 420.0f, 180.0f,
                 0.10f, 0.05f, 0.20f,
                 0.10f, 0.05f, 0.20f,
                 0.20f, 0.05f, 0.30f,
                 0.20f, 0.05f, 0.30f);

        // Accent bar above/below the panel
        drawQuad(SCREEN_WIDTH/2.0f, SCREEN_HEIGHT/2.0f + 90.0f, 420.0f, 6.0f,
                 1.0f, 0.20f, 0.20f, 1.0f, 0.20f, 0.20f,
                 1.0f, 0.60f, 0.10f, 1.0f, 0.60f, 0.10f);
        drawQuad(SCREEN_WIDTH/2.0f, SCREEN_HEIGHT/2.0f - 90.0f, 420.0f, 6.0f,
                 1.0f, 0.20f, 0.20f, 1.0f, 0.20f, 0.20f,
                 1.0f, 0.60f, 0.10f, 1.0f, 0.60f, 0.10f);

        // "GAME OVER" title - STANDARD FONT SIZE (pixelSize 8.0f)
        std::string title = "GAME OVER";
        float titleSize = 8.0f; // Standard font size
        float titleX = SCREEN_WIDTH/2.0f - textWidth(title, titleSize) / 2.0f;
        drawText(title, titleX, SCREEN_HEIGHT/2.0f + 55.0f, titleSize, 1.0f, 0.35f, 0.35f);

        // Final score - STANDARD FONT SIZE (pixelSize 6.0f - consistent with live score)
        std::string scoreText = "SCORE: " + std::to_string(score);
        float scoreSize = 6.0f; // Standard font size
        float scoreX = SCREEN_WIDTH/2.0f - textWidth(scoreText, scoreSize) / 2.0f;
        drawText(scoreText, scoreX, SCREEN_HEIGHT/2.0f + 5.0f, scoreSize, 1.0f, 0.9f, 0.4f);

        // Restart prompt - STANDARD FONT SIZE (pixelSize 4.0f)
        std::string restartText = "PRESS R TO RESTART";
        float restartSize = 4.0f; // Standard font size
        float restartX = SCREEN_WIDTH/2.0f - textWidth(restartText, restartSize) / 2.0f;
        drawText(restartText, restartX, SCREEN_HEIGHT/2.0f - 50.0f, restartSize, 0.7f, 0.9f, 1.0f);
    }

    drawHUD();

    // Display score in console
    static int lastScore = -1;
    if (score != lastScore && !gameOver) {
        std::cout << "\rScore: " << score << "    " << std::flush;
        lastScore = score;
    }
}

int main() {
    // Initialize GLFW
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    // Create window
    GLFWwindow* window = glfwCreateWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "Space Shooter", NULL, NULL);
    if (!window) {
        std::cout << "Failed to create window" << std::endl;
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);

    // Load GLAD
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cout << "Failed to initialize GLAD" << std::endl;
        return -1;
    }

    // FIX: explicitly set the viewport - don't rely on it being initialized
    // correctly by the driver before the first resize event.
    glViewport(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);

    // Initialize shaders
    initShaders();

    // Setup
    glClearColor(0.02f, 0.02f, 0.05f, 1.0f);
    srand((unsigned int)time(NULL));
    generateStars(120);

    std::cout << "=== SPACE SHOOTER ===" << std::endl;
    std::cout << "Controls: A/D to move, SPACE to shoot, ESC to quit" << std::endl;
    std::cout << "You have 3 lives. Press R to restart when game over" << std::endl;
    std::cout << "Score: 0" << std::flush;

    // Game loop
    while (!glfwWindowShouldClose(window)) {
        processInput(window);
        updateGame();
        render();

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glfwTerminate();
    return 0;
}