#include "engine.h"

enum state {start, play, over};
state screen;

struct Tile {
    unique_ptr<Rect> rect;
    string word;
    int catID;
    bool solved = false;
    bool selected = false;
};

vector<Tile> tiles;
vector<string> categoryNames;
unique_ptr<Rect> submitButton;
unique_ptr<Rect> deselectButton;
int mistakesRemaining = 4;
int solvedCount = 0;
string message = "";
bool won = false;

// Colors
color originalFill, pressFill, connection1, connection2, connection3, connection4, backColor, buttonFill, textDark, textLight;;

Engine::Engine() : keys() {
    this->initWindow();
    this->initShaders();
    this->initShapes();

    backColor= {1.00f, 1.00f, 1.00f, 1.0f};
    originalFill= {0.94f, 0.93f, 0.91f, 1.0f};
    pressFill= {0.35f, 0.35f, 0.33f, 1.0f};
    buttonFill= {0.20f, 0.20f, 0.20f, 1.0f};

    connection1= {0.98f, 0.87f, 0.44f, 1.0f}; // yellow
    connection2= {0.63f, 0.76f, 0.35f, 1.0f}; // green
    connection3= {0.69f, 0.77f, 0.94f, 1.0f}; // blue
    connection4= {0.73f, 0.51f, 0.77f, 1.0f}; // purple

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
    fontRenderer = make_unique<FontRenderer>(shaderManager->getShader("text"), "../res/fonts/MxPlus_IBM_BIOS.ttf", 24);

    // Set uniforms
    textShader.setVector2f("vertex", vec4(100, 100, .5, .5));
    shapeShader.use();
    shapeShader.setMatrix4("projection", this->PROJECTION);
}

void Engine::initShapes() {
    // red spawn button centered in the top left corner
    spawnButton = make_unique<Rect>(shapeShader, vec2{width/2,height/2}, vec2{100, 50}, color{1, 0, 0, 1});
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

    if (screen == play) {
        float speed = 5.0f;
        vec2 pos = spawnButton->getPos();
        vec2 size = spawnButton->getSize();

        if (keys[GLFW_KEY_UP])    pos.y -= speed;
        if (keys[GLFW_KEY_DOWN])  pos.y += speed;
        if (keys[GLFW_KEY_LEFT])  pos.x -= speed;
        if (keys[GLFW_KEY_RIGHT]) pos.x += speed;

        float halfW = size.x / 2.0f;
        float halfH = size.y / 2.0f;
        pos.x = std::max(halfW, std::min(pos.x, width - halfW));
        pos.y = std::max(halfH, std::min(pos.y, height - halfH));

        spawnButton->setPos(pos);
    }

    MouseY = height - MouseY; // Invert y-axis of mouse position
    // Hint: one of the indices is GLFW_KEY_UP
    bool buttonOverlapsMouse = spawnButton->isOverlapping(vec2(MouseX, MouseY));
    bool mousePressed = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;


    // Mouse position is inverted because the origin of the window is in the top left corner

    // TODO: keep button clicked
    if (screen == play) {
        if (buttonOverlapsMouse) {
            if (mousePressed) {
                spawnButton->setColor(pressFill);
            }
        } else {
            spawnButton->setColor(originalFill);
        }

        // Check if button was released this frame (pressed last frame, not pressed now, and mouse is over it)
        if (mousePressedLastFrame && !mousePressed && buttonOverlapsMouse) {
            spawnConfetti();
        }
    }

        // Save mousePressed for next frame
        mousePressedLastFrame = mousePressed;
    }

    void Engine::update() {
        // Calculate delta time
        float currentFrame = glfwGetTime();
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;
        if (confetti.size() >= 100) {
            screen = over;
        }
        // If the size of the confetti vector reaches 100, change screen to over
    }

    void Engine::render() {
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f); // Set background color
        glClear(GL_COLOR_BUFFER_BIT);

        // Set shader to draw shapes
        shapeShader.use();

        // Render differently depending on screen
        switch (screen) {
            case start: {
                string message = "Press s to start";
                float scale = 1.0f;
                float textWidth;
                textWidth = message.length() * 12 * scale;
                // (12 * message.length()) is the offset to center text.
                // 12 pixels is the width of each character scaled by 1.
                // NOTE: This line changes the shader being used to the font shader.
                //  If you want to draw shapes again after drawing text,
                //  you'll need to call shapeShader.use() again first.
                this->fontRenderer->renderText(message, width/2 - (12 * message.length()), height/2, projection, 1, vec3{1, 1, 1});
                break;
            }
            case play: {
                for (const auto &piece : confetti) {
                    piece->setUniforms();
                    piece->draw();
                }

                spawnButton->setUniforms();
                spawnButton->draw();

                shapeShader.use();

                // Render font on top of spawn button
                fontRenderer->renderText("Spawn", spawnButton->getPos().x - 30, spawnButton->getPos().y - 5, projection, 0.5, vec3{1, 1, 1});
                break;
            }
            case over: {
                string message = "You win!";
                float scale = 1.0f;
                float textWidth = message.length() * 12 * scale;
                fontRenderer->renderText(message, (width / 2.0f) - (textWidth / 2.0f), height / 2.0f, PROJECTION, scale, vec3{1, 1, 1});
                break;
            }
        }

        glfwSwapBuffers(window);
    }


void Engine::spawnConfetti() {
    vec2 pos = {rand() % (int)width, rand() % (int)height};
    float confettiSize = 1.0f + (confetti.size() % 100);
    vec2 size = {confettiSize, confettiSize};
    color color = {float(rand() % 10 / 10.0), float(rand() % 10 / 10.0), float(rand() % 10 / 10.0), 1.0f};
    confetti.push_back(make_unique<Rect>(shapeShader, pos, size, color));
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