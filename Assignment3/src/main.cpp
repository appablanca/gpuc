#include <iostream>
#include <cstdlib>
#define VULKAN_HPP_DISPATCH_LOADER_DYNAMIC 1
#include <vulkan/vulkan.hpp>
#include <fstream>
#include <vector>
#include "initialization.h"
#include "utils.h"
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image.h"
#include "stb_image_write.h"
#include "A3Task1.h"
#include "A3Task2.h"
#include "A3Task3.h"
#include "renderdoc.h"

void run_A3_task1(AppResources &app, float* data, int w, int h){
    int size = w*h;

    // Edge Detection
    /*float kern[3][3] = {
        { -0.125, -0.125, -0.125 },
        { -0.125, 1.0f, -0.125 },
        { -0.125, -0.125, -0.125 }
    };*/

    // Gaussian Filter
    float kern[3][3] = {
        { 0.0625, 0.125, 0.0625 },
        { 0.125, 0.25f, 0.125 },
        { 0.0625, 0.125, 0.0625 }
    };

    // Sobel Filter
    /*float kern[3][3] = {
        { -1, 0, 1 },
        { -2, 0, 2 },
        { -1, 0, 1 }
    };*/

    std::cout << "==== 3x3 Convolution ===" << std::endl;

    std::cout<<"Input kernel:"<<std::endl;
    std::cout<<"--------------"<<std::endl;

    A3Task1 a3Task1(data, kern, w, h);
    A3Task1CPU convCPU(app, 16, 16);

    a3Task1.evaluateSolution(convCPU);
    std::cout<<"--------------"<<std::endl;

    convCPU.cleanup();
    std::cout << "inside time: " << convCPU.insideTime << " ms" << std::endl;

    std::cout << size / (convCPU.mstime / 1 / 1000) / 1000000000 << " GE/s" << std::endl <<std::endl;
}

void run_A3_task2(AppResources &app, float* data,int w, int h){
    int size = w*h;
    std::cout << "==== Separable Convolution ===" << std::endl;

    // you can use two different vectors, in this case we use the same, but feel free to play around
    // Gaussian Filter
    std::vector<float> uvH = {0.0625, 0.125, 0.0625};
    std::vector<float> uvV = uvH;

    // Sobel Filter
    // std::vector<float> uvV = {1.f, 2.f, 1.f};
    // std::vector<float> uvH = {-1.f, 0.f, 1.f};

    // you can use a loop to change the workgroup values :)
    uint32_t workGroupSizes_x[2] = {32, 8};
    uint32_t workGroupSizes_y[2] = {16, 16};
    A3Task2 a3Task2(data, uvH, uvV, w, h, 3u, 3u);

    A3Task2CPU sepCPU(app, workGroupSizes_x, workGroupSizes_y);
    a3Task2.evaluateSolution(sepCPU);
    sepCPU.cleanup();
    std::cout<<"--------------"<<std::endl;

    std::cout << "inside time: " << sepCPU.insideTime << " ms" << std::endl;
    std::cout << size / (sepCPU.mstime / 1 / 1000) / 1000000000 << " GE/s" << std::endl << std::endl;
}

void run_A3_task3(AppResources &app, float* data,int w, int h){
    int size = w*h;

    A3Task3 t3(data, w*h, 26);
    A3Task3CPU histCPU(app, 128);
    t3.evaluateSolution(histCPU);

    std::cout<<"=== REFERENCE ==="<<std::endl;
    print_histogram(t3.reference);
    std::cout<<"=== RESULT ==="<<std::endl;
    print_histogram(histCPU.result());
    std::cout << "==== histogram naive atomics ===" << std::endl;
    std::cout << size / (histCPU.mstime / 1 / 1000) / 1000000000 << " GE/s" << std::endl;
    std::cout << "inside time: " << histCPU.insideTime << " ms\t" << size / (histCPU.insideTime / 1 / 1000) / 1000000000 << " GE/s"<< std::endl;

    histCPU.cleanup();
    histCPU.useLocalOpti();
    t3.evaluateSolution(histCPU);

    std::cout<<"=== RESULT ==="<<std::endl;
    print_histogram(histCPU.result());
    std::cout << "==== histogram local atomics ===" << std::endl;
    std::cout << size / (histCPU.mstime / 1 / 1000) / 1000000000 << " GE/s" << std::endl;
    std::cout << "inside time: " << histCPU.insideTime << " ms\t" << size / (histCPU.insideTime / 1 / 1000) / 1000000000 << " GE/s"<< std::endl;
    histCPU.cleanup();
}

int main()
{
    try
    {
        AppResources app;

        initApp(app);

        renderdoc::initialize();
        renderdoc::startCapture();

        float mstime = 0;
        float mstimesq = 0;
        int w,h,n;
        mstime = 0;
        float *data = stbi_loadf((workingDir + "images/the_starry_night.jpg").c_str(), &w, &h, &n, 1);
        if (data==NULL){
            std::cout<<"error starry night not loaded"<<std::endl;
            return 0;
        }

        run_A3_task1(app, data, w, h);

        run_A3_task2(app, data, w, h);

        run_A3_task3(app, data, w, h);

        renderdoc::endCapture();
        app.destroy();
        free(data);
    }
    catch (vk::SystemError &err)
    {
        std::cout << "vk::SystemError: " << err.what() << std::endl;
        exit(-1);
    }
    catch (std::exception &err)
    {
        std::cout << "std::exception: " << err.what() << std::endl;
        exit(-1);
    }
    catch (...)
    {
        std::cout << "unknown error/n";
        exit(-1);
    }
    return EXIT_SUCCESS;
}