/**
 * @file packetStream.hpp
 * @author your name (you@domain.com)
 * @brief 
 * @version 0.1
 * @date 2026-11-29
 * 
 * @copyright Copyright (c) 2026
 * 
 */

#include <expected>
#include <meta>
#include <future>
#include "dataPacket.hpp"
#include "logger.hpp"
#include "dataStructures/threadsafeQueue.hpp"

class PacketStream {

    ThreadsafeQueue<DataPacket::ptr>queue_;

    std::unique_ptr<CarLogger> logger_;

    std::future<std::expected<void, std::string>> streamResult_;

    DataPacket::ptr getPacket() {
        auto pkt = queue_.wait_and_pop();
        return std::move(*pkt);
    }

    /**
      * @brief Streaming run function.  Reads data from the queue and the logger dispatches it appropriately
      * 
      * @return std::expected<void, std::string> Nothing on success, string with each failure message on exit
      */
    std::expected<void, std::string> run(){
        PacketType messageType = PacketType::NO_DATA;
        std::expected<void, std::string> writeResult;
        std::stringstream errorMsgs;
        while (messageType != PacketType::END_OF_DATA){

            DataPacket::ptr packet = getPacket();
            messageType = packet->packetType();
            writeResult = logger_->logPacket(std::move(packet));
            
            if (!writeResult.has_value()){
               errorMsgs << writeResult.error() << "\n";
            }
        }
    
        std::string errMsg = errorMsgs.str();
        return errMsg.empty() ? std::expected<void, std::string>() : std::unexpected(errMsg);
    }

    public:
    // takes ownership of the logger
    PacketStream(size_t n, std::unique_ptr<CarLogger> logger):queue_{n}, logger_{std::move(logger)},
    streamResult_{std::async(std::launch::async, [this](){return run();})}{}

    // Returns ownership of the logger to caller
    std::unique_ptr<CarLogger> logger() {return std::move(logger_);}


    template <typename T>
    void send(std::vector<T>&& data){
        DataPacket::ptr pkt = std::make_unique<CarDataPacket<T>>(std::move(data));
        queue_.wait_and_push(std::move(pkt));
    }

    void endOfData(){
    }

    /**
     * @brief Waits for all streamed and queued data to be completed. Adsd an
     * 
     */
    std::expected<void, std::string> completeStream(){
        queue_.wait_and_push(std::make_unique<EndOfData>());
        return streamResult_.get();
    }
};
