#include <Eigen/Core>
#include <thread>

#include "Application.h"

int main(int argc, char *argv[]) {
    Eigen::setNbThreads(std::thread::hardware_concurrency());
    Eigen::initParallel();
    const QtApp::Application app(argc, argv);
    return app.exec();
}

