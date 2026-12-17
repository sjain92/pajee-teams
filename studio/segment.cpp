#include <opencv2/dnn.hpp>
#include <cstdio>
#include <mutex>
#include <opencv2/imgproc.hpp>

// RGB8 input/output buffers are owned by the calling studio worker.
extern "C" int pajee_mask(const char *model, const unsigned char *rgb, int width, int height,
                          unsigned char *alpha)
{
    try {
        static std::mutex lock;
        std::lock_guard<std::mutex> guard(lock);
        static cv::dnn::Net net = cv::dnn::readNetFromONNX(model);
        static const bool configured = []{ cv::setNumThreads(2); return true; }();
        (void)configured;
        cv::Mat input(height, width, CV_8UC3, const_cast<unsigned char *>(rgb));
        net.setInput(cv::dnn::blobFromImage(input, 1./127.5, cv::Size(192,192), cv::Scalar::all(127.5)));
        cv::Mat scores = net.forward();
        if (scores.dims != 4 || scores.size[0] != 1 || scores.size[1] != 2) { std::fprintf(stderr, "Unexpected segmentation tensor dimensions: %d\n", scores.dims); return 1; }
        cv::Mat back(scores.size[2], scores.size[3], CV_32F, scores.ptr<float>(0,0));
        cv::Mat person(back.size(), CV_32F, scores.ptr<float>(0,1));
        cv::Mat mask;
        cv::compare(person, back, mask, cv::CMP_GT);
        cv::Mat result(height, width, CV_8U, alpha);
        cv::resize(mask, result, result.size(), 0, 0, cv::INTER_LINEAR);
        return 0;
    } catch (const cv::Exception &exc) { std::fprintf(stderr, "%s\n", exc.what()); return 1; }
}
