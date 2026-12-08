#include "screen.h"
#include <iostream>
#include "global.h"
#include "nes/nes.h"
#include <glad/gl.h>

void Screen::setQSize(float x0, float x1, float y0, float y1)
{
    qSizes.push_back(x0);
    qSizes.push_back(y0);
    qSizes.push_back(x1);
    qSizes.push_back(y0);
    qSizes.push_back(x0);
    qSizes.push_back(y1);
    qSizes.push_back(x1);
    qSizes.push_back(y0);
    qSizes.push_back(x1);
    qSizes.push_back(y1);
    qSizes.push_back(x0);
    qSizes.push_back(y1);
}

void Screen::recreateTexture(unsigned int &texture, size_t i, int width, int height)
{
    glGenTextures(1, &texture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);

    glTextureStorage2D(texture, 1, GL_RGBA8, width, height);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); // Für CRT Shader
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

Screen::Screen()
{
    glGenVertexArrays(1, &vao);
    glCreateBuffers(1, &ssbo);
    glCreateBuffers(1, &uvssbo);
    
    unsigned int vertex, fragmentBasic, fragmentCRT;
    int success;
    char infoLog[512];

    vertex = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vertex, 1, &vs, NULL);
    glCompileShader(vertex);

    glGetShaderiv(vertex, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        glGetShaderInfoLog(vertex, 512, NULL, infoLog);
        std::cout << "ERROR::SHADER::VERTEX::COMPILATION_FAILED\n" << infoLog << std::endl;
        throw;
    };

    fragmentBasic = glCreateShader(GL_FRAGMENT_SHADER);

    glShaderSource(fragmentBasic, 1, &fs, NULL);
    glCompileShader(fragmentBasic);
    glGetShaderiv(fragmentBasic, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        glGetShaderInfoLog(fragmentBasic, 512, NULL, infoLog);
        std::cout << "ERROR::SHADER::FRAGMENT::COMPILATION_FAILED\n" << infoLog << std::endl;
        throw;
    };

    fragmentCRT = glCreateShader(GL_FRAGMENT_SHADER);

    glShaderSource(fragmentCRT, 1, &fixingPixelArt, NULL);
    glCompileShader(fragmentCRT);
    glGetShaderiv(fragmentCRT, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        glGetShaderInfoLog(fragmentCRT, 512, NULL, infoLog);
        std::cout << "ERROR::SHADER::FRAGMENT::COMPILATION_FAILED\n" << infoLog << std::endl;
        throw;
    };

    basicShader = glCreateProgram();
    glAttachShader(basicShader, vertex);
    glAttachShader(basicShader, fragmentBasic);
    glLinkProgram(basicShader);

    glGetProgramiv(basicShader, GL_LINK_STATUS, &success);
    if (!success)
    {
        glGetProgramInfoLog(basicShader, 512, NULL, infoLog);
        std::cout << "ERROR::SHADER::PROGRAM::LINKING_FAILED\n" << infoLog << std::endl;
        throw;
    }

    crtShader = glCreateProgram();
    glAttachShader(crtShader, vertex);
    glAttachShader(crtShader, fragmentCRT);
    glLinkProgram(crtShader);

    glGetProgramiv(crtShader, GL_LINK_STATUS, &success);
    if (!success)
    {
        glGetProgramInfoLog(crtShader, 512, NULL, infoLog);
        std::cout << "ERROR::SHADER::PROGRAM::LINKING_FAILED\n" << infoLog << std::endl;
        throw;
    }

    glDeleteShader(vertex);
    glDeleteShader(fragmentBasic);
    glDeleteShader(fragmentCRT);

    glUseProgram(basicShader);
    
    // recreateTexture(mainTexture, 256,240);

    glNamedBufferData(ssbo, quad.size()*sizeof(float), quad.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssbo);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo);
    
    glNamedBufferData(uvssbo, quad.size()*sizeof(float), quad.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, uvssbo);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, uvssbo);
    glUseProgram(crtShader);
    
}

void Screen::present()
{
    if(globalConfig.useCRTShader){
        glUseProgram(crtShader);
    }
    else{
        glUseProgram(basicShader);
    }
    glClear(GL_COLOR_BUFFER_BIT);
    glBindVertexArray(vao);
    for(size_t i = 0; i < screens; i++){
        if(globalConfig.useCRTShader){
            glUniform1ui(glGetUniformLocation(crtShader, "quadOffset"), 6u * i);
            glUniform3f(glGetUniformLocation(crtShader, "iResolution"), iResolutionX[i], iResolutionY[i], 1);
        }
        else{
            glUniform1ui(glGetUniformLocation(basicShader, "quadOffset"), 6u * i);
            glUniform3f(glGetUniformLocation(basicShader, "iResolution"), iResolutionX[i], iResolutionY[i], 1);
        }

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, screenTextures[i]);
        glDrawArrays(GL_TRIANGLES, 0, 6); // 6 Punkte
    }
    glBindVertexArray(0);
}

void Screen::setPixelColor(int x, int y, vec3 c)
{
    glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, 1, 1, GL_RGB, GL_UNSIGNED_BYTE, &c);
}

void Screen::copyBufferToScreen(const uint8_t *buffer, const size_t screen)
{
    if(screens == 0) return;
    glBindTexture(GL_TEXTURE_2D, screenTextures[screen]);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, console->getX(), console->getY(), GL_RGBA, GL_UNSIGNED_BYTE, buffer); // Annahme, jeder Bildschirm ist "gleich" groß (gleiche Pixelzahl)
}

unsigned int Screen::getScreenTexture() const
{
    return 0;
}

// Abbildung des Konsolen-Seitenverhätnisses auf den Bildschirm
std::vector<vec4> Screen::computeRect(int x, int y, const ScreenConfiguration &config){

    std::vector<vec4> res;
    iResolutionX.clear();
    iResolutionY.clear();

    float consoleX = console->getX() * config.totalWidthMul;
    float consoleY = console->getY() * config.totalHeightMul;

    float scale = std::min(x / consoleX, y / consoleY);
    float x0 = (x - consoleX * scale) / 2;
    float y0 = (y - consoleY * scale) / 2;

    int touchScreen = console->getTouchArea().has_value() ? console->getTouchArea().value().second : -1;

    int i = 0;

    for(const auto &setting : config.screens){
        
        float sx0 = x0 + setting.xOffset * scale;
        float sy0 = y0 + setting.yOffset * scale;
        
        float sx1 = sx0 + console->getX() * scale * setting.scaling;
        float sy1 = sy0 + console->getY() * scale * setting.scaling;
        
        iResolutionX.push_back(sx1 - sx0);
        iResolutionY.push_back(sy1 - sy0);

        if(touchScreen == i){
            const auto rect = console->getTouchArea().value().first;
            touchX0 = rect.left * scale * setting.scaling + sx0;
            touchY0 = rect.top * scale * setting.scaling + sy0;
            float touchW = rect.right - rect.left;
            float touchH = rect.bottom - rect.top;
            touchX1 = touchX0 + touchW * scale * setting.scaling;
            touchY1 = touchY0 + touchH * scale * setting.scaling;
        }

        // Skalierung auf [0,1]
    
        sx0 /= x;
        sx1 /= x;
        sy0 /= y;
        sy1 /= y;
    
        // Skalierung auf NDC im Shader
        res.push_back(vec4(sx0,sx1,1-sy1,1-sy0));
        i++;
    }


    return res;
}

void Screen::onSwitchConsole()
{
    for(const auto &t : screenTextures){
        glDeleteTextures(1, &t);
    }
    ScreenConfiguration conf = console->getScreenConfig();
    screens = conf.screens.size();
    std::cout << "screens: " <<  screens << "\n";
    screenTextures = std::vector<unsigned int>(screens);
    // recreateTexture(mainTexture, console->getX() * conf.totalWidthMul, console->getY() * conf.totalHeightMul);

    for(size_t i = 0; i < screenTextures.size(); i++){
        recreateTexture(screenTextures[i], i, console->getX() * conf.screens[i].scaling, console->getY() * conf.screens[i].scaling);
    }
    updateFramebufferSize(width, height);
}

// Konstantes Seitenverhältnis
void Screen::updateFramebufferSize(int w, int h)
{
    width = w;
    height = h;
    ScreenConfiguration conf = console->getScreenConfig();
    std::vector<vec4> xxyy = computeRect(w,h, conf);

    qSizes = std::vector<float>();
    for(size_t i = 0; i < screens; i++){
        setQSize(xxyy[i].x, xxyy[i].y, xxyy[i].z, xxyy[i].w);
    }
    glNamedBufferData(ssbo, qSizes.size()*sizeof(float), qSizes.data(), GL_STATIC_DRAW);
    
    glViewport(0, 0, w, h);
}
