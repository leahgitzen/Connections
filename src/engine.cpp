#include "engine.h"

#include <fstream>
#include <sstream>

enum state {start, play, over};
state screen;

struct Tile {
    unique_ptr<Rect> rect;
    string word;
    int categoryId = 0;
    bool isSolved = false;
    bool isSelected = false;
};

struct SolvedGroup {
    int catID;
    string title;
    string wordsLine;
    unique_ptr<Rect> banner;
};

struct Category {
    string title;
    vector<string> words;
};

static vector<Category> loadCategories(const string& path) {
    vector<Category> all;
    ifstream file(path);
    if (!file.is_open()) {
        cout << "Could not open " << path << endl;
        return all;
    }

    string line;
    while (getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back(); // Windows line endings
        if (line.empty() || line[0] == '#') continue;              // skip blanks/comments

        stringstream ss(line);
        string field;
        vector<string> fields;
        while (getline(ss, field, ',')) fields.push_back(field);

        if (fields.size() != 5) continue;                          // title + 4 words

        Category c;
        c.title = fields[0];
        c.words.assign(fields.begin() + 1, fields.end());
        all.push_back(c);
    }
    return all;
}

vector<SolvedGroup> solvedGroups;

vector<Tile> tiles;
vector<string> categoryNames;
unique_ptr<Rect> submitButton;
unique_ptr<Rect> deselectButton;
int mistakesRemaining = 4;
int solvedCount = 0;
bool pendingWin = false;
float winDelayTimer = 0.0f;
const float WIN_DISPLAY_DURATION = 1.5f;
string message = "";
bool won = false;

// Colors
color originalFill, pressFill, connection1, connection2, connection3, connection4, backColor, buttonFill, textDark, textLight;;

Engine::Engine() : keys() {
    this->initWindow();
    this->initShaders();

    backColor= {0.96f, 0.90f, 0.78f, 1.0f};
    originalFill= {0.94f, 0.93f, 0.91f, 1.0f};
    pressFill= {0.35f, 0.35f, 0.33f, 1.0f};
    buttonFill= {0.20f, 0.20f, 0.20f, 1.0f};

    connection1= {0.98f, 0.87f, 0.44f, 1.0f}; // yellow
    connection2= {0.63f, 0.76f, 0.35f, 1.0f}; // green
    connection3= {0.69f, 0.77f, 0.94f, 1.0f}; // blue
    connection4= {0.73f, 0.51f, 0.77f, 1.0f}; // purple

    this->initShapes();
}

Engine::~Engine() {}

unsigned int Engine::initWindow(bool debug) {
    // glfw: initialize and configure
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_FALSE);
#endif
    glfwWindowHint(GLFW_RESIZABLE, false);

    window = glfwCreateWindow(width, height, "engine", nullptr, nullptr);
    glfwMakeContextCurrent(window);

    // glad: load all OpenGL function pointers
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        cout << "Failed to initialize GLAD" << endl;
        return -1;
    }

    // OpenGL configuration
    glViewport(0, 0, width, height);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glfwSwapInterval(1);

    return 0;
}

void Engine::initShaders() {
    // load shader manager
    shaderManager = make_unique<ShaderManager>();

    // Load shader into shader manager and retrieve it
    shapeShader = this->shaderManager->loadShader("../res/shaders/shape.vert", "../res/shaders/shape.frag",  nullptr, "shape");

    // Configure text shader and renderer
    textShader = shaderManager->loadShader("../res/shaders/text.vert", "../res/shaders/text.frag", nullptr, "text");
    //fontRenderer = make_unique<FontRenderer>(shaderManager->getShader("text"), "../res/fonts/MxPlus_IBM_BIOS.ttf", 24);
    fontRenderer = make_unique<FontRenderer>(shaderManager->getShader("text"),"../res/fonts/Roboto-Bold.ttf",32);

    // Set uniforms
    textShader.setVector2f("vertex", vec4(100, 100, .5, .5));
    shapeShader.use();
    shapeShader.setMatrix4("projection", this->PROJECTION);
}

void Engine::initShapes() {
    tiles.clear();
    solvedGroups.clear();
    mistakesRemaining = 4;
    solvedCount = 0;
    pendingWin = false;
    winDelayTimer = 0.0f;
    message = "Create four groups of four!";
    won = false;

    static vector<Category> allCategories = loadCategories("../connections_categories.csv");

    std::random_device rd;
    std::mt19937 g(rd());

    vector<Category> pool = allCategories;
    std::shuffle(pool.begin(), pool.end(), g);

    categoryNames.clear();
    std::vector<std::pair<std::string, int>> wordPool;
    for (int i = 0; i < 4 && i < (int)pool.size(); ++i) {
        categoryNames.push_back(pool[i].title);
        for (const auto& w : pool[i].words) wordPool.push_back({w, i});
    }

    std::shuffle(wordPool.begin(), wordPool.end(), g);

    float tileW = 140.0f;
    float tileH = 70.0f;
    float padding = 12.0f;
    float gridWidth = (4 * tileW) + (3 * padding);
    float gridHeight = (4 * tileH) + (3 * padding);

    float startX = (width - gridWidth) / 2.0f + (tileW / 2.0f);
    float startY = (height + gridHeight) / 2.0f - (tileH / 2.0f) + 30.0f;

    for (int i = 0; i < 16; ++i) {
        int row = i / 4;
        int col = i % 4;
        vec2 pos = {
            startX + col * (tileW + padding),
            startY - row * (tileH + padding)
        };

        Tile t;
        t.rect = make_unique<Rect>(shapeShader, pos, vec2{tileW, tileH}, originalFill);
        t.word = wordPool[i].first;
        t.categoryId = wordPool[i].second;
        tiles.push_back(std::move(t));
    }

    submitButton = make_unique<Rect>(shapeShader, vec2{width / 2.0f + 85.0f, 75.0f}, vec2{140.0f, 45.0f}, buttonFill);
    deselectButton = make_unique<Rect>(shapeShader, vec2{width / 2.0f - 85.0f, 75.0f}, vec2{140.0f, 45.0f}, buttonFill);
}

void Engine::processInput() {
    glfwPollEvents();

    // Set keys to true if pressed, false if released
    for (int key = 0; key < 1024; ++key) {
        if (glfwGetKey(window, key) == GLFW_PRESS)
            keys[key] = true;
        else if (glfwGetKey(window, key) == GLFW_RELEASE)
            keys[key] = false;
    }

    // Close window if escape key is pressed
    if (keys[GLFW_KEY_ESCAPE])
        glfwSetWindowShouldClose(window, true);

    // Mouse position saved to check for collisions
    glfwGetCursorPos(window, &MouseX, &MouseY);

    if (screen == start && keys[GLFW_KEY_S]) {
        screen = play;
    }
    // Hint: The index is GLFW_KEY_S

    MouseY = height - MouseY; // Invert y-axis of mouse position
    // Hint: one of the indices is GLFW_KEY_UP

    if (screen == over && keys[GLFW_KEY_R]) { // restart game
        initShapes();
        screen = play;
    }

    bool mousePressed = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    vec2 mousePos(MouseX, MouseY);
    bool clicked = mousePressedLastFrame && !mousePressed;

    if (screen == play && clicked) {
        vec2 mousePos(MouseX, MouseY);

        int selectedCount = 0;
        for (const auto& t : tiles) {
            if (t.isSelected) selectedCount++;
        }

        for (auto& t : tiles) {
            if (!t.isSolved && t.rect->isOverlapping(mousePos)) {
                if (t.isSelected) {
                    t.isSelected = false;
                    t.rect->setColor(originalFill);
                } else if (selectedCount < 4) {
                    t.isSelected = true;
                    t.rect->setColor(pressFill);
                    selectedCount++;
                }
            }
        }
    }

    if (screen == play && clicked && deselectButton->isOverlapping(mousePos)) {
        for (auto& t : tiles) {
            if (!t.isSolved) {
                t.isSelected = false;
                t.rect->setColor(originalFill);
            }
        }
    }

    if (screen == play && clicked && submitButton->isOverlapping(mousePos)) {
        vector<Tile*> selectedTiles;
        for (auto& t : tiles) {
            if (t.isSelected) selectedTiles.push_back(&t);
        }

        if (selectedTiles.size() == 4) {
            int targetCat = selectedTiles[0]->categoryId;
            int matchCount = 0;
            for (auto* t : selectedTiles) {
                if (t->categoryId == targetCat) matchCount++;
            }

            if (matchCount == 4) {
                string joinedWords = selectedTiles[0]->word + ", " +
                                     selectedTiles[1]->word + ", " +
                                     selectedTiles[2]->word + ", " +
                                     selectedTiles[3]->word;

                for (auto* t : selectedTiles) {
                    t->isSolved = true;
                    t->isSelected = false;
                }

                solvedGroups.push_back(SolvedGroup {
                    targetCat,
                    categoryNames[targetCat],
                    joinedWords,
                    nullptr
                });

                solvedCount++;
                message = "Found: " + categoryNames[targetCat];
                refreshLayout();
                if (solvedCount == 4) {
                    won = true;
                    pendingWin = true;
                    winDelayTimer = WIN_DISPLAY_DURATION;
                }
            } else {
                mistakesRemaining--;
                int counts[4] = {0, 0, 0, 0};
                for (auto* t : selectedTiles) counts[t->categoryId]++;
                bool oneAway = (counts[0] == 3 || counts[1] == 3 || counts[2] == 3 || counts[3] == 3);

                message = oneAway ? "One away!" : "Incorrect guess.";
            }
        }
    }
    mousePressedLastFrame = mousePressed;
}


void Engine::update() {
    float currentFrame = glfwGetTime();
    deltaTime = currentFrame - lastFrame;
    lastFrame = currentFrame;

    if (screen == play) {
        if (pendingWin) {
            winDelayTimer -= deltaTime;
            if (winDelayTimer <= 0.0f) {
                pendingWin = false;
                screen = over;
            }
        } else if (mistakesRemaining <= 0) {
            won = false;
            screen = over;
        }
    }

    // if (screen == play) {
    //     if (solvedCount == 4) {
    //         won = true;
    //         screen = over;
    //     } else if (mistakesRemaining <= 0) {
    //         won = false;
    //         screen = over;
    //     }
    // }
}

    void Engine::render() {
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f); // Set background color
    glClear(GL_COLOR_BUFFER_BIT);

    // Set shader to draw shapes
    shapeShader.use();

    // Render differently depending on screen
    switch (screen) {
        case start: {
            string title = "CONNECTIONS";
            string startPrompt = "Press s to start";

            float titleScale = 1.0f;
            float promptScale = 0.75f;

            float titleW = fontRenderer->getTextWidth(title, titleScale);
            float promptW = fontRenderer->getTextWidth(startPrompt, promptScale);

            fontRenderer->renderText(title, (width * 0.5f) - (titleW * 0.5f), (height * 0.5f) + 30.0f, PROJECTION, titleScale, vec3{0.95f, 0.95f, 0.95f});
            fontRenderer->renderText(startPrompt, (width * 0.5f) - (promptW * 0.5f), (height * 0.5f) - 20.0f, PROJECTION, promptScale, vec3{0.75f, 0.75f, 0.75f});
            break;
        }
        case play: {
            // 1. Draw solved category banners at the top
            for (const auto& group : solvedGroups) {
                shapeShader.use();
                group.banner->setUniforms();
                group.banner->draw();

                float titleScale = 0.55f;
                float wordsScale = 0.45f;
                float titleW = group.title.length() * 12.0f * titleScale;
                float wordsW = group.wordsLine.length() * 12.0f * wordsScale;

                fontRenderer->renderText(
                    group.title,
                    group.banner->getPos().x - (titleW / 2.0f),
                    group.banner->getPos().y + 6.0f,
                    PROJECTION, titleScale, vec3{0.1f, 0.1f, 0.1f}
                );
                fontRenderer->renderText(
                    group.wordsLine,
                    group.banner->getPos().x - (wordsW / 2.0f),
                    group.banner->getPos().y - 16.0f,
                    PROJECTION, wordsScale, vec3{0.1f, 0.1f, 0.1f}
                );
            }

            // 2. Draw only remaining unsolved tiles below the solved banners
            for (const auto& t : tiles) {
                if (t.isSolved) continue;

                shapeShader.use();
                t.rect->setUniforms();
                t.rect->draw();

                // center word
                float textScale = 0.48f;
                float textW = fontRenderer->getTextWidth(t.word, textScale);
                vec3 textColor = t.isSelected ? vec3{1.0f, 1.0f, 1.0f} : vec3{0.1f, 0.1f, 0.1f};
                fontRenderer->renderText(
                    t.word,
                    t.rect->getPos().x - (textW * 0.5f),
                    t.rect->getPos().y - 6.0f,
                    PROJECTION, textScale, textColor
                );
            }

            // 3. Draw buttons and status text
            shapeShader.use();
            submitButton->setUniforms();
            submitButton->draw();
            deselectButton->setUniforms();
            deselectButton->draw();

            fontRenderer->renderText("SUBMIT", submitButton->getPos().x - 36.0f, submitButton->getPos().y - 6.0f, PROJECTION, 0.5f, vec3{1, 1, 1});
            fontRenderer->renderText("DESELECT", deselectButton->getPos().x - 48.0f, deselectButton->getPos().y - 6.0f, PROJECTION, 0.5f, vec3{1, 1, 1});

            float statusW = message.length() * 12.0f * 0.6f;
            fontRenderer->renderText(message, (width / 2.0f) - (statusW / 2.0f), height - 45.0f, PROJECTION, 0.6f, vec3{0.9f, 0.9f, 0.9f});

            string mistakesText = "Mistakes remaining: " + std::to_string(mistakesRemaining);
            float mistakesW = mistakesText.length() * 12.0f * 0.55f;
            fontRenderer->renderText(mistakesText, (width / 2.0f) - (mistakesW / 2.0f), 130.0f, PROJECTION, 0.55f, vec3{0.8f, 0.8f, 0.8f});
            break;
        }
        case over: {
            string endMessage = won ? "Splendid! You won!" : "Next time! Out of guesses.";
            string restart = "Press R to play again";
            float msgW = endMessage.length() * 12.0f * 0.9f;
            float resW = restart.length() * 12.0f * 0.6f;

            fontRenderer->renderText(endMessage, (width / 2.0f) - (msgW / 2.0f), height / 2.0f + 20.0f, PROJECTION, 0.9f, vec3{0.9f, 0.9f, 0.9f});
            fontRenderer->renderText(restart, (width / 2.0f) - (resW / 2.0f), height / 2.0f - 30.0f, PROJECTION, 0.6f, vec3{0.7f, 0.7f, 0.7f});
            break;
        }
    }

    glfwSwapBuffers(window);
}

void Engine::refreshLayout() {
    float tileW = 140.0f;
    float tileH = 70.0f;
    float padding = 12.0f;
    float gridWidth = (4.0f * tileW) + (3.0f * padding);
    float gridHeight = (4.0f * tileH) + (3.0f * padding);

    float leftEdge = (width - gridWidth) / 2.0f;
    float topRowCenterY = (height + gridHeight) / 2.0f - (tileH / 2.0f) + 30.0f;

    color catColors[4] = {connection1, connection2, connection3, connection4};

    // 1. Position solved category banners starting from the top row
    for (size_t i = 0; i < solvedGroups.size(); ++i) {
        float bannerCenterX = leftEdge + (gridWidth / 2.0f);
        float bannerCenterY = topRowCenterY - i * (tileH + padding);
        solvedGroups[i].banner = make_unique<Rect>(
            shapeShader,
            vec2{bannerCenterX, bannerCenterY},
            vec2{gridWidth, tileH},
            catColors[solvedGroups[i].catID]
        );
    }

    // 2. Position unsolved tiles into the remaining slots below solved banners
    size_t slotIndex = solvedGroups.size() * 4;
    for (auto& t : tiles) {
        if (t.isSolved) continue;

        int row = static_cast<int>(slotIndex / 4);
        int col = static_cast<int>(slotIndex % 4);
        float centerX = leftEdge + (tileW / 2.0f) + col * (tileW + padding);
        float centerY = topRowCenterY - row * (tileH + padding);

        t.rect->setPos(vec2{centerX, centerY});
        t.rect->setSize(vec2{tileW, tileH});
        t.rect->setColor(t.isSelected ? pressFill : originalFill);
        slotIndex++;
    }
}



bool Engine::shouldClose() {
    return glfwWindowShouldClose(window);
}

GLenum Engine::glCheckError_(const char *file, int line) {
    GLenum errorCode;
    while ((errorCode = glGetError()) != GL_NO_ERROR) {
        string error;
        switch (errorCode) {
            case GL_INVALID_ENUM:                  error = "INVALID_ENUM"; break;
            case GL_INVALID_VALUE:                 error = "INVALID_VALUE"; break;
            case GL_INVALID_OPERATION:             error = "INVALID_OPERATION"; break;
            case GL_STACK_OVERFLOW:                error = "STACK_OVERFLOW"; break;
            case GL_STACK_UNDERFLOW:               error = "STACK_UNDERFLOW"; break;
            case GL_OUT_OF_MEMORY:                 error = "OUT_OF_MEMORY"; break;
            case GL_INVALID_FRAMEBUFFER_OPERATION: error = "INVALID_FRAMEBUFFER_OPERATION"; break;
        }
        cout << error << " | " << file << " (" << line << ")" << endl;
    }
    return errorCode;
}