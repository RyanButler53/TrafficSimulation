/**
 * @file dataPacket.hpp
 * @author Ryan Butler
 * @brief Data Packet for sending data between the simulation and the logging thread
 * @version 0.1
 * @date 2026-06-07
 * 
 * @copyright Copyright (c) 2026
 * 
 */

#pragma once

#include <meta>
#include "logStructs.hpp"
#include "checkpoint.hpp"

enum class DataType : unsigned char {
    NO_DATA = 0,
    END_OF_DATA = 1,
    SNAPSHOT_DATA = 2,
    CAR_DATA = 3,
    CHECKPOINT_DATA = 4
};


struct DataPacket {

    using ptr = std::unique_ptr<DataPacket>;

    virtual PacketType packetType() const = 0;

};

template <typename Data_t>
class CarDataPacket : public DataPacket {

    std::vector<Data_t> data_; /// Vector of data for all the underlying data
    PacketType dType_;
    public:

    CarDataPacket() = default;
    CarDataPacket(std::vector<Data_t>&& cars):
        data_{std::move(cars)},
        dType_{std::meta::extract<PacketType>(std::meta::annotations_of_with_type(^^Data_t, ^^PacketType)[0])}{}
  
    /**
     * @brief Moves the data to the caller
     * 
     * @return std::vector<Data_t>&& rvalue reference to the underlying data. 
     */
    std::vector<Data_t>&& moveData(){return std::move(data_);}

    PacketType packetType() const override {return dType_;}
};
  
using CarMetadataPacket = CarDataPacket<CarData>;
using CarSnapshotPacket = CarDataPacket<CarSnapshot>;
using CheckpointPacket  = CarDataPacket<Checkpoint>;

/**
 * @brief Small struct to represent the end of data. 
 * 
 */
struct EndOfData : public DataPacket {

    PacketType packetType() const override {return PacketType::END_OF_DATA;}
};
