/**
 * @file queryGenerator.hpp
 * @author Ryan Butler
 * @brief Declares the Query Generator class to build SQL queries from structs using reflection
 * @version 0.1
 * @date 2026-12-30
 * 
 * @copyright Copyright (c) 2026
 * 
 */

#pragma once

#include <meta>
#include <format>
#include <string>
#include <print>
#include <pqxx/pqxx>
#include <sstream>
#include "shared/databaseTags.hpp"

struct Query {
    std::string queryStr_;
    pqxx::params params_;
};

class QueryGenerator {

    template <std::meta::info info>
    std::string_view getTable(){
        constexpr auto annotation = std::meta::annotations_of_with_type(info, ^^DBTags::Table)[0];
        static_assert(std::meta::is_annotation(annotation));
        std::string_view table = std::meta::extract<DBTags::Table>(std::meta::constant_of(annotation)).name;
        return table;
    }

    public:

    /**
     * @brief Inserts object into table with specified primary keys (which are outside the struct)
     * 
     * @tparam T 
     * @param tableName 
     * @param obj 
     * @param pkeys 
     * @return std::string 
     */
    template <typename T>
    Query insert(T obj, std::vector<std::string> pkeys, pqxx::params pkeysParams)
        {
        // Ge the table
        std::string_view table = getTable<^^T>();

        std::stringstream queryStream;
        queryStream << std::format("INSERT INTO {} (", table);
        size_t numColumns = pkeys.size();
        for (std::string pkey : pkeys){
            queryStream << pkey << ", ";
        }
        static constexpr auto ctx = std::meta::access_context::current();
        template for (constexpr auto mem : std::define_static_array(std::meta::nonstatic_data_members_of(^^T, ctx))){

            // Skip member if it is annotated with skipMem annotation
            if constexpr (!std::define_static_array(std::meta::annotations_of_with_type(mem, ^^DBTags::ExcludeFromTable)).empty()) {continue;}

            std::string_view column;
            // If the member is marked with DBTags::Column, then the column name must get extracted form it. 
            static constexpr auto annotations = std::define_static_array(std::meta::annotations_of_with_type(mem, ^^DBTags::Column));
            if constexpr(!annotations.empty()){
                column = std::meta::extract<DBTags::Column>(std::meta::constant_of(annotations.front())).name;
            } else {
                column = std::meta::identifier_of(mem);
            }
            pkeysParams.append(obj.[:mem:]);
            queryStream << column << ", ";
            ++numColumns;
        }
        queryStream.seekp(-2, std::ios::cur);
        queryStream << ")\nVALUES (";
        for (int i = 1; i < numColumns + 1; ++i){
            queryStream << std::format("${}, ", i);
        }
        queryStream.seekp(-2, std::ios::end);
        queryStream << ")";
        std::string query = queryStream.str();
        query.pop_back();
        return {query, pkeysParams};
    }

    /**
     * @brief Build up a SELECT query getting all columns from class T, including the extra columns
     * 
     * @tparam T Type to get the columns of
     * @param tail Inner join/Where other filtering of the query
     * @param extraColumns Vector of extra columns to add to the query
     * @return std::string SQL query getting all non-skipped fields from the database
     */
    template <typename T>
    std::string select(std::string jobname, std::string tail, std::vector<std::string> extraColumns = {}){

        std::stringstream queryStream;
        queryStream << "SELECT ";
        for (auto col : extraColumns){
            queryStream << col << ", ";
        }
        static constexpr auto ctx = std::meta::access_context::current();
        template for (constexpr auto mem : std::define_static_array(std::meta::nonstatic_data_members_of(^^T, ctx))){

            // Skip member if it is annotated with skipMem annotation
            if constexpr (!std::define_static_array(std::meta::annotations_of_with_type(mem, ^^DBTags::ExcludeFromTable)).empty()) {continue;}

            // If the member is marked with DBTags::Column, then the column name must get extracted form it. 
            static constexpr auto annotations = std::define_static_array(std::meta::annotations_of_with_type(mem, ^^DBTags::Column));
            if constexpr(!annotations.empty()){
                queryStream << std::meta::extract<DBTags::Column>(std::meta::constant_of(annotations.front())).name;
            } else {
                queryStream << std::meta::identifier_of(mem);
            }
            queryStream << ", ";
        }
        queryStream.seekp(-2, std::ios::cur);
        std::string_view table = getTable<^^T>();
        std::string innerjoin = std::format(" INNER JOIN TrafficJobs ON TrafficJobs.JobID = {}.JobID WHERE TrafficJobs.jobname = $1", table);
        queryStream << " FROM " << table << innerjoin << tail;
        
        return queryStream.str();
    }

};
