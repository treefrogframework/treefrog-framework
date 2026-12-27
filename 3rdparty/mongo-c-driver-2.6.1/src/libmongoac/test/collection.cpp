// Copyright 2009-present MongoDB, Inc.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
// http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include <mongoac/collection.h>

//

#include <mongoac/test/array.hh>
#include <mongoac/test/bson.hh>
#include <mongoac/test/client.hh>
#include <mongoac/test/error.hh>
#include <mongoac/test/memory.hh>
#include <mongoac/test/string.hh>

#include <mongoac/aggregate_options.h>
#include <mongoac/client.h>
#include <mongoac/cursor.h>
#include <mongoac/database.h>
#include <mongoac/delete_options.h>
#include <mongoac/delete_result.h>
#include <mongoac/error.h>
#include <mongoac/find_options.h>
#include <mongoac/future.h>
#include <mongoac/insert_many_result.h>
#include <mongoac/insert_one_result.h>
#include <mongoac/replace_options.h>
#include <mongoac/runtime.h>
#include <mongoac/update_options.h>
#include <mongoac/update_result.h>

#include <bson/bson.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstddef>
#include <cstdint>
#include <set>
#include <string_view>

using mongoac::test::doesnotexist_uri;
using mongoac::test::from_mongoac;
using mongoac::test::make_unique;
using mongoac::test::operator""_bson;
using mongoac::test::operator""_sv;
using mongoac::test::default_uri;
using mongoac::test::to_array;
using mongoac::test::to_bson;
using mongoac::test::to_mongoac;

namespace {

void check_inserted_ids(mongoac_insert_many_result_t const* result, std::size_t expected, mongoac_error_t* error) {
    CHECK(mongoac_insert_many_result_get_inserted_ids_len(result) == expected);

    for (std::uintptr_t i = 0u; i < expected; ++i) {
        CAPTURE(i);

        auto const id_owner = from_mongoac(mongoac_insert_many_result_get_inserted_ids_get(result, i, error));
        REQUIRE_MONGOAC_ERROR_OK(error);
        auto const id = REQUIRE_BSON_STATIC(id_owner);

        auto const iter = REQUIRE_BSON_ITER_FIND(id, "v");
        CHECK(bson_iter_type(&iter) == BSON_TYPE_OID);
    }
}

void check_update_result(
    mongoac_update_result_t const* result,
    std::uint64_t matched,
    std::uint64_t modified,
    mongoac_error_t* error) {
    CHECK(mongoac_update_result_get_matched_count(result, error) == matched);
    CHECK(mongoac_update_result_get_modified_count(result, error) == modified);
    CHECK_MONGOAC_ERROR_OK(error);

    auto const upserted_id = from_mongoac(mongoac_update_result_get_upserted_id(result, error));
    CHECK_MONGOAC_ERROR_OK(error);
    CHECK(upserted_id == nullptr);
}

} // namespace

TEST_CASE("destroy", "[mongoac][collection]") {
    SECTION("null") {
        mongoac_collection_destroy(nullptr);
        SUCCEED();
    }
}

TEST_CASE("clone", "[mongoac][collection]") {
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(doesnotexist_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_get_database(client, to_mongoac("db"), nullptr), &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    SECTION("null") {
        auto const copy = make_unique(mongoac_collection_clone(nullptr), &mongoac_collection_destroy);
        CHECK(copy == nullptr);
    }

    SECTION("basic") {
        auto const copy_owner = make_unique(mongoac_collection_clone(coll), &mongoac_collection_destroy);
        auto const copy = copy_owner.get();
        CHECK(copy != nullptr);

        CHECK(coll != copy);

        auto const rt_orig = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const rt_copy = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(copy), &mongoac_runtime_destroy);

        CHECK(mongoac_runtime_address(rt_orig.get()) == mongoac_runtime_address(rt_copy.get()));
        CHECK(from_mongoac(mongoac_collection_get_name(coll)) == from_mongoac(mongoac_collection_get_name(copy)));

        SUCCEED("TODO: validate collection options are inherited using command monitoring events");
    }

    SECTION("custom") {
        SUCCEED("TODO: validate collection options are inherited using command monitoring events");
    }
}

TEST_CASE("get_client", "[mongoac][collection]") {
    SECTION("null") {
        CHECK(mongoac_collection_get_client(nullptr) == nullptr);
    }

    SECTION("basic") {
        auto const c1 =
            REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(doesnotexist_uri(), nullptr), &mongoac_client_destroy);
        auto const db =
            REQUIRE_MAKE_UNIQUE(mongoac_client_get_database(c1.get(), "db"_sv, nullptr), &mongoac_database_destroy);
        auto const coll = REQUIRE_MAKE_UNIQUE(
            mongoac_database_get_collection(db.get(), "coll"_sv, nullptr), &mongoac_collection_destroy);

        auto const c2 = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_client(coll.get()), &mongoac_client_destroy);
        CHECK(c2.get() != nullptr);
        CHECK(c1.get() != c2.get());
        CHECK(mongoac_client_get_runtime_address(c1.get()) == mongoac_client_get_runtime_address(c2.get()));
    }
}

TEST_CASE("get_name", "[mongoac][collection]") {
    SECTION("null") {
        CHECK(from_mongoac(mongoac_collection_get_name(nullptr)) == "");
    }

    SECTION("basic") {
        auto const client_owner =
            REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(doesnotexist_uri(), nullptr), &mongoac_client_destroy);
        auto const client = client_owner.get();
        auto const db_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_client_get_database(client, to_mongoac("db"), nullptr), &mongoac_database_destroy);
        auto const db = db_owner.get();

        auto const name = GENERATE(values<std::string_view>({"", "coll", "a.b.c"}));

        auto const coll = REQUIRE_MAKE_UNIQUE(
            mongoac_database_get_collection(db, to_mongoac(name), nullptr), &mongoac_collection_destroy);

        CHECK(from_mongoac(mongoac_collection_get_name(coll.get())) == name);
    }
}

TEST_CASE("count_documents", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();

    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_count_documents"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state. A non-existing collection counts as zero documents.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null coll") {
        CHECK(mongoac_collection_count_documents(nullptr, nullptr, {}, nullptr, error) == 0u);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
    }

    SECTION("null filter") {
        CHECK(mongoac_collection_count_documents(coll, nullptr, {}, nullptr, error) == 0u);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};

        CHECK(mongoac_collection_count_documents(coll, nullptr, {&bytes, 1u}, nullptr, error) == 0u);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
    }

    SECTION("basic") {
        auto const filter_all = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_all.get()), nullptr, error) == 0u);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_all.get()), nullptr, error) == 3u);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const filter_x2 = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_x2.get()), nullptr, error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);
    }

    SECTION("rejected filter operator") {
        // Per the CRUD spec, countDocuments uses a $match stage, so $where is not supported.
        // The command is forwarded to the server, which rejects it.
        auto const filter_where = REQUIRE_MAKE_UNIQUE(R"({"$where": "true"})"_bson, &bson_destroy);

        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_where.get()), nullptr, error) == 0u);
        CHECK_MONGOAC_ERROR_CATEGORY(error, MONGOAC_ERROR_CATEGORY_SERVER);
        CHECK_MONGOAC_ERROR_MESSAGE_CONTAINS(error, "$where is not allowed");
    }
}

TEST_CASE("count_documents_async", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();

    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_count_documents_async"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state. A non-existing collection counts as zero documents.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null coll") {
        auto const future = make_unique(
            mongoac_collection_count_documents_async(nullptr, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future.get() == nullptr);
    }

    SECTION("null filter") {
        auto const future =
            make_unique(mongoac_collection_count_documents_async(coll, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future.get() == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};

        auto const future = make_unique(
            mongoac_collection_count_documents_async(coll, nullptr, {&bytes, 1u}, nullptr), &mongoac_future_destroy);
        CHECK(future.get() == nullptr);
    }

    SECTION("rejected filter operator") {
        // Per the CRUD spec, countDocuments uses a $match stage, so $where is not supported.
        // The command is forwarded to the server, which rejects it; the error surfaces via the future.
        auto const filter_where = REQUIRE_MAKE_UNIQUE(R"({"$where": "true"})"_bson, &bson_destroy);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_count_documents_async(coll, nullptr, to_mongoac(filter_where.get()), nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();

        {
            auto const runtime = REQUIRE_MAKE_UNIQUE(mongoac_client_get_runtime(client), &mongoac_runtime_destroy);
            mongoac_runtime_block_on(runtime.get(), future, error);
            CHECK_MONGOAC_ERROR_OK(error);
        }

        CHECK(mongoac_future_get_uint64(future, error) == 0u);
        CHECK_MONGOAC_ERROR_CATEGORY(error, MONGOAC_ERROR_CATEGORY_SERVER);
        CHECK_MONGOAC_ERROR_MESSAGE_CONTAINS(error, "$where is not allowed");
    }

    SECTION("basic") {
        auto const filter_all = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);

        {
            auto const future_owner = REQUIRE_MAKE_UNIQUE(
                mongoac_collection_count_documents_async(coll, nullptr, to_mongoac(filter_all.get()), nullptr),
                &mongoac_future_destroy);
            auto const future = future_owner.get();

            {
                auto const runtime = REQUIRE_MAKE_UNIQUE(mongoac_client_get_runtime(client), &mongoac_runtime_destroy);
                mongoac_runtime_block_on(runtime.get(), future, error);
                CHECK_MONGOAC_ERROR_OK(error);
            }

            CHECK(mongoac_future_get_uint64(future, error) == 0u);
            CHECK_MONGOAC_ERROR_OK(error);
        }

        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter_x2 = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_count_documents_async(coll, nullptr, to_mongoac(filter_x2.get()), nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();

        {
            auto const runtime = REQUIRE_MAKE_UNIQUE(mongoac_client_get_runtime(client), &mongoac_runtime_destroy);
            mongoac_runtime_block_on(runtime.get(), future, error);
            CHECK_MONGOAC_ERROR_OK(error);
        }

        CHECK(mongoac_future_get_uint64(future, error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);
    }
}

TEST_CASE("drop", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();

    SECTION("null") {
        mongoac_collection_drop(nullptr, nullptr, nullptr, error);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
    }

    SECTION("basic") {
        auto const client_owner =
            REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
        auto const client = client_owner.get();
        auto const db_owner =
            REQUIRE_MAKE_UNIQUE(mongoac_client_get_database(client, "db"_sv, nullptr), &mongoac_database_destroy);
        auto const db = db_owner.get();
        auto const coll_owner =
            REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
        auto const coll = coll_owner.get();

        mongoac_collection_drop(coll, nullptr, nullptr, error);
        CHECK_MONGOAC_ERROR_OK(error);
    }
}

TEST_CASE("drop_async", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();

    SECTION("null") {
        auto const future =
            make_unique(mongoac_collection_drop_async(nullptr, nullptr, nullptr), &mongoac_future_destroy);
        CHECK(future.get() == nullptr);
    }

    SECTION("basic") {
        auto const client_owner =
            REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
        auto const client = client_owner.get();
        auto const db_owner =
            REQUIRE_MAKE_UNIQUE(mongoac_client_get_database(client, "db"_sv, nullptr), &mongoac_database_destroy);
        auto const db = db_owner.get();
        auto const coll_owner =
            REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
        auto const coll = coll_owner.get();

        auto const future_owner =
            REQUIRE_MAKE_UNIQUE(mongoac_collection_drop_async(coll, nullptr, nullptr), &mongoac_future_destroy);
        auto const future = future_owner.get();

        {
            auto const runtime = REQUIRE_MAKE_UNIQUE(mongoac_client_get_runtime(client), &mongoac_runtime_destroy);
            mongoac_runtime_block_on(runtime.get(), future, error);
            CHECK_MONGOAC_ERROR_OK(error);
        }

        mongoac_future_get_void(future, error);
        CHECK_MONGOAC_ERROR_OK(error);
    }
}

TEST_CASE("estimated_document_count", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();

    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_estimated_document_count"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state. A non-existing collection counts as zero documents.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null") {
        CHECK(mongoac_collection_estimated_document_count(nullptr, nullptr, error) == 0u);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
    }

    SECTION("basic") {
        CHECK(mongoac_collection_estimated_document_count(coll, nullptr, error) == 0u);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        CHECK(mongoac_collection_estimated_document_count(coll, nullptr, error) == 3u);
        CHECK_MONGOAC_ERROR_OK(error);
    }
}

TEST_CASE("estimated_document_count_async", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();

    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_estimated_document_count_async"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state. A non-existing collection counts as zero documents.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null") {
        auto const future =
            make_unique(mongoac_collection_estimated_document_count_async(nullptr, nullptr), &mongoac_future_destroy);
        CHECK(future.get() == nullptr);
    }

    SECTION("basic") {
        {
            auto const future_owner = REQUIRE_MAKE_UNIQUE(
                mongoac_collection_estimated_document_count_async(coll, nullptr), &mongoac_future_destroy);
            auto const future = future_owner.get();

            {
                auto const runtime = REQUIRE_MAKE_UNIQUE(mongoac_client_get_runtime(client), &mongoac_runtime_destroy);
                mongoac_runtime_block_on(runtime.get(), future, error);
                CHECK_MONGOAC_ERROR_OK(error);
            }

            CHECK(mongoac_future_get_uint64(future, error) == 0u);
            CHECK_MONGOAC_ERROR_OK(error);
        }

        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_estimated_document_count_async(coll, nullptr), &mongoac_future_destroy);
        auto const future = future_owner.get();

        {
            auto const runtime = REQUIRE_MAKE_UNIQUE(mongoac_client_get_runtime(client), &mongoac_runtime_destroy);
            mongoac_runtime_block_on(runtime.get(), future, error);
            CHECK_MONGOAC_ERROR_OK(error);
        }

        CHECK(mongoac_future_get_uint64(future, error) == 3u);
        CHECK_MONGOAC_ERROR_OK(error);
    }
}

TEST_CASE("find_one", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();

    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_find_one"_sv, nullptr), &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        CHECK(from_mongoac(mongoac_collection_find_one(nullptr, nullptr, {}, nullptr, error)) == nullptr);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
    }

    SECTION("null filter") {
        CHECK(from_mongoac(mongoac_collection_find_one(coll, nullptr, {}, nullptr, error)) == nullptr);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};

        CHECK(from_mongoac(mongoac_collection_find_one(coll, nullptr, {&bytes, 1u}, nullptr, error)) == nullptr);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
    }

    SECTION("not found") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        CHECK(
            from_mongoac(mongoac_collection_find_one(coll, nullptr, to_mongoac(filter.get()), nullptr, error)) ==
            nullptr);
        CHECK_MONGOAC_ERROR_OK(error);
    }

    SECTION("basic") {
        auto const insert =
            REQUIRE_MAKE_UNIQUE(R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);

        auto const result_owner =
            from_mongoac(mongoac_collection_find_one(coll, nullptr, to_mongoac(filter.get()), nullptr, error));
        CHECK_MONGOAC_ERROR_OK(error);
        auto const result = REQUIRE_BSON_STATIC(result_owner);

        auto const iter = REQUIRE_BSON_ITER_FIND(result, "x");
        CHECK(bson_iter_type(&iter) == BSON_TYPE_INT32);
        CHECK(bson_iter_int32(&iter) == 2);
    }
}

TEST_CASE("find_one_async", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();

    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_find_one_async"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const future =
            make_unique(mongoac_collection_find_one_async(nullptr, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null filter") {
        auto const future =
            make_unique(mongoac_collection_find_one_async(coll, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};

        auto const future = make_unique(
            mongoac_collection_find_one_async(coll, nullptr, {&bytes, 1u}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("not found") {
        auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const runtime = runtime_owner.get();

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_find_one_async(coll, nullptr, to_mongoac(filter.get()), nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        CHECK(mongoac_future_get_optional_bson(future, error).ptr == nullptr);
        CHECK_MONGOAC_ERROR_OK(error);
    }

    SECTION("basic") {
        auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const runtime = runtime_owner.get();

        auto const insert =
            REQUIRE_MAKE_UNIQUE(R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_find_one_async(coll, nullptr, to_mongoac(filter.get()), nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const view = mongoac_future_get_optional_bson(future, error);
        CHECK_MONGOAC_ERROR_OK(error);
        auto const result = REQUIRE_BSON_STATIC(view);

        auto const iter = REQUIRE_BSON_ITER_FIND(result, "x");
        CHECK(bson_iter_type(&iter) == BSON_TYPE_INT32);
        CHECK(bson_iter_int32(&iter) == 2);
    }
}

TEST_CASE("get_runtime", "[mongoac][collection]") {
    SECTION("null") {
        auto const runtime = make_unique(mongoac_collection_get_runtime(nullptr), &mongoac_runtime_destroy);
        CHECK(runtime.get() == nullptr);
    }

    SECTION("basic") {
        auto const client_owner =
            REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(doesnotexist_uri(), nullptr), &mongoac_client_destroy);
        auto const client = client_owner.get();
        auto const db_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_client_get_database(client, to_mongoac("db"), nullptr), &mongoac_database_destroy);
        auto const db = db_owner.get();

        auto const coll =
            REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);

        auto const runtime = make_unique(mongoac_collection_get_runtime(coll.get()), &mongoac_runtime_destroy);
        CHECK(runtime.get() != nullptr);
    }

    SECTION("unique") {
        auto const c1 =
            REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(doesnotexist_uri(), nullptr), &mongoac_client_destroy);
        auto const c2 =
            REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(doesnotexist_uri(), nullptr), &mongoac_client_destroy);
        auto const d1 = REQUIRE_MAKE_UNIQUE(
            mongoac_client_get_database(c1.get(), to_mongoac("db"), nullptr), &mongoac_database_destroy);
        auto const d2 = REQUIRE_MAKE_UNIQUE(
            mongoac_client_get_database(c2.get(), to_mongoac("db"), nullptr), &mongoac_database_destroy);

        auto const coll1 = REQUIRE_MAKE_UNIQUE(
            mongoac_database_get_collection(d1.get(), "coll"_sv, nullptr), &mongoac_collection_destroy);
        auto const coll2 = REQUIRE_MAKE_UNIQUE(
            mongoac_database_get_collection(d2.get(), "coll"_sv, nullptr), &mongoac_collection_destroy);

        auto const r1 = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll1.get()), &mongoac_runtime_destroy);
        auto const r2 = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll2.get()), &mongoac_runtime_destroy);

        CHECK(mongoac_runtime_address(r1.get()) != mongoac_runtime_address(r2.get()));
    }

    SECTION("shared") {
        auto const client =
            REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(doesnotexist_uri(), nullptr), &mongoac_client_destroy);
        auto const db = REQUIRE_MAKE_UNIQUE(
            mongoac_client_get_database(client.get(), to_mongoac("db"), nullptr), &mongoac_database_destroy);

        auto const c1 = REQUIRE_MAKE_UNIQUE(
            mongoac_database_get_collection(db.get(), "coll"_sv, nullptr), &mongoac_collection_destroy);
        auto const c2 = REQUIRE_MAKE_UNIQUE(mongoac_collection_clone(c1.get()), &mongoac_collection_destroy);

        auto const r1 = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(c1.get()), &mongoac_runtime_destroy);
        auto const r2 = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(c2.get()), &mongoac_runtime_destroy);

        CHECK(mongoac_runtime_address(r1.get()) == mongoac_runtime_address(r2.get()));
    }
}

TEST_CASE("get_runtime_address", "[mongoac][collection]") {
    SECTION("null") {
        CHECK(mongoac_collection_get_runtime_address(nullptr) == std::uintptr_t{});
    }

    SECTION("basic") {
        auto const client =
            REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(doesnotexist_uri(), nullptr), &mongoac_client_destroy);
        auto const db =
            REQUIRE_MAKE_UNIQUE(mongoac_client_get_database(client.get(), "db"_sv, nullptr), &mongoac_database_destroy);
        auto const coll = REQUIRE_MAKE_UNIQUE(
            mongoac_database_get_collection(db.get(), "coll"_sv, nullptr), &mongoac_collection_destroy);

        auto const runtime = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll.get()), &mongoac_runtime_destroy);
        CHECK(mongoac_runtime_address(runtime.get()) == mongoac_collection_get_runtime_address(coll.get()));
    }
}

TEST_CASE("insert_many", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_insert_many"_sv, nullptr), &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    SECTION("null collection") {
        auto const result = make_unique(
            mongoac_collection_insert_many(nullptr, nullptr, {}, nullptr, error), &mongoac_insert_many_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null documents") {
        auto const result = make_unique(
            mongoac_collection_insert_many(coll, nullptr, {}, nullptr, error), &mongoac_insert_many_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null document element") {
        auto const doc = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const docs = to_array<mongoac_bson_view_t>({to_mongoac(doc.get()), {}});

        auto const result = make_unique(
            mongoac_collection_insert_many(coll, nullptr, {docs.data(), docs.size()}, nullptr, error),
            &mongoac_insert_many_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid BSON document element") {
        std::uint8_t const bytes = {};
        auto const doc = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const docs = to_array<mongoac_bson_view_t>({to_mongoac(doc.get()), {&bytes, 1u}});

        auto const result = make_unique(
            mongoac_collection_insert_many(coll, nullptr, {docs.data(), docs.size()}, nullptr, error),
            &mongoac_insert_many_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("empty documents") {
        auto const doc = REQUIRE_MAKE_UNIQUE(R"({})"_bson, &bson_destroy);
        auto const view = to_mongoac(doc.get());

        auto const result = make_unique(
            mongoac_collection_insert_many(coll, nullptr, {&view, 0u}, nullptr, error),
            &mongoac_insert_many_result_destroy);
        CHECK_MONGOAC_ERROR_CATEGORY(error, MONGOAC_ERROR_CATEGORY_RUST);
        CHECK_MONGOAC_ERROR_MESSAGE_CONTAINS(error, "No documents provided to insert_many");
        CHECK(result == nullptr);
    }

    SECTION("basic") {
        auto const x = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const y = REQUIRE_MAKE_UNIQUE(R"({"y": 2})"_bson, &bson_destroy);
        auto const z = REQUIRE_MAKE_UNIQUE(R"({"z": 3})"_bson, &bson_destroy);

        auto const docs =
            to_array<mongoac_bson_view_t>({to_mongoac(x.get()), to_mongoac(y.get()), to_mongoac(z.get())});

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_insert_many(coll, nullptr, {docs.data(), docs.size()}, nullptr, error),
            &mongoac_insert_many_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const result = result_owner.get();

        check_inserted_ids(result, docs.size(), error);

        auto const missing = from_mongoac(mongoac_insert_many_result_get_inserted_ids_get(result, docs.size(), error));
        CHECK_MONGOAC_ERROR_OK(error);
        CHECK(missing == nullptr);
    }
}

TEST_CASE("insert_many_async", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_insert_many_async"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    SECTION("null collection") {
        auto const future =
            make_unique(mongoac_collection_insert_many_async(nullptr, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null documents") {
        auto const future =
            make_unique(mongoac_collection_insert_many_async(coll, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null document element") {
        auto const doc = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const docs = to_array<mongoac_bson_view_t>({to_mongoac(doc.get()), {}});

        auto const future = make_unique(
            mongoac_collection_insert_many_async(coll, nullptr, {docs.data(), docs.size()}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON document element") {
        std::uint8_t const bytes = {};
        auto const doc = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const docs = to_array<mongoac_bson_view_t>({to_mongoac(doc.get()), {&bytes, 1u}});

        auto const future = make_unique(
            mongoac_collection_insert_many_async(coll, nullptr, {docs.data(), docs.size()}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("empty documents") {
        auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const runtime = runtime_owner.get();

        auto const doc = REQUIRE_MAKE_UNIQUE(R"({})"_bson, &bson_destroy);
        auto const view = to_mongoac(doc.get());

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_insert_many_async(coll, nullptr, {&view, 0u}, nullptr), &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const result = mongoac_future_get_insert_many_result(future, error);
        CHECK_MONGOAC_ERROR_CATEGORY(error, MONGOAC_ERROR_CATEGORY_RUST);
        CHECK_MONGOAC_ERROR_MESSAGE_CONTAINS(error, "No documents provided to insert_many");
        CHECK(result == nullptr);
    }

    SECTION("basic") {
        auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const runtime = runtime_owner.get();

        auto const x = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const y = REQUIRE_MAKE_UNIQUE(R"({"y": 2})"_bson, &bson_destroy);
        auto const z = REQUIRE_MAKE_UNIQUE(R"({"z": 3})"_bson, &bson_destroy);

        auto const docs =
            to_array<mongoac_bson_view_t>({to_mongoac(x.get()), to_mongoac(y.get()), to_mongoac(z.get())});

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_insert_many_async(coll, nullptr, {docs.data(), docs.size()}, nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const result = mongoac_future_get_insert_many_result(future, error);
        CHECK_MONGOAC_ERROR_OK(error);
        REQUIRE(result != nullptr);

        check_inserted_ids(result, docs.size(), error);
    }
}

TEST_CASE("insert_one", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_insert_one"_sv, nullptr), &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    SECTION("null collection") {
        auto const result = make_unique(
            mongoac_collection_insert_one(nullptr, nullptr, {}, nullptr, error), &mongoac_insert_one_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null document") {
        auto const result = make_unique(
            mongoac_collection_insert_one(coll, nullptr, {}, nullptr, error), &mongoac_insert_one_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid BSON document") {
        std::uint8_t const bytes = {};
        auto const result = make_unique(
            mongoac_collection_insert_one(coll, nullptr, {&bytes, 1u}, nullptr, error),
            &mongoac_insert_one_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("basic") {
        auto const doc = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_insert_one(coll, nullptr, to_mongoac(doc.get()), nullptr, error),
            &mongoac_insert_one_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const id_owner = from_mongoac(mongoac_insert_one_result_get_inserted_id(result_owner.get(), error));
        CHECK_MONGOAC_ERROR_OK(error);
        auto const id = REQUIRE_BSON_STATIC(id_owner);

        auto const iter = REQUIRE_BSON_ITER_FIND(id, "v");
        CHECK(bson_iter_type(&iter) == BSON_TYPE_OID);
    }
}

TEST_CASE("insert_one_async", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_insert_one_async"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    SECTION("null collection") {
        auto const future =
            make_unique(mongoac_collection_insert_one_async(nullptr, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null document") {
        auto const future =
            make_unique(mongoac_collection_insert_one_async(coll, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON document") {
        std::uint8_t const bytes = {};
        auto const future = make_unique(
            mongoac_collection_insert_one_async(coll, nullptr, {&bytes, 1u}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("basic") {
        auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const runtime = runtime_owner.get();

        auto const doc = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_insert_one_async(coll, nullptr, to_mongoac(doc.get()), nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const result = mongoac_future_get_insert_one_result(future, error);
        CHECK_MONGOAC_ERROR_OK(error);
        REQUIRE(result != nullptr);

        auto const id_owner = from_mongoac(mongoac_insert_one_result_get_inserted_id(result, error));
        CHECK_MONGOAC_ERROR_OK(error);
        auto const id = REQUIRE_BSON_STATIC(id_owner);

        auto const iter = REQUIRE_BSON_ITER_FIND(id, "v");
        CHECK(bson_iter_type(&iter) == BSON_TYPE_OID);
    }
}

TEST_CASE("delete_many", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_delete_many"_sv, nullptr), &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const result = make_unique(
            mongoac_collection_delete_many(nullptr, nullptr, {}, nullptr, error), &mongoac_delete_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null filter") {
        auto const result = make_unique(
            mongoac_collection_delete_many(coll, nullptr, {}, nullptr, error), &mongoac_delete_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};
        auto const result = make_unique(
            mongoac_collection_delete_many(coll, nullptr, {&bytes, 1u}, nullptr, error),
            &mongoac_delete_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("no match") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_delete_many(coll, nullptr, to_mongoac(filter.get()), nullptr, error),
            &mongoac_delete_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        CHECK(mongoac_delete_result_get_deleted_count(result_owner.get(), error) == 0u);
        CHECK_MONGOAC_ERROR_OK(error);
    }

    SECTION("basic") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter_x2 = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_delete_many(coll, nullptr, to_mongoac(filter_x2.get()), nullptr, error),
            &mongoac_delete_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        CHECK(mongoac_delete_result_get_deleted_count(result_owner.get(), error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const filter_all = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_all.get()), nullptr, error) == 2u);
        CHECK_MONGOAC_ERROR_OK(error);
    }

    SECTION("all of several matches") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 1}, {"x": 1}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_delete_many(coll, nullptr, to_mongoac(filter.get()), nullptr, error),
            &mongoac_delete_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        CHECK(mongoac_delete_result_get_deleted_count(result_owner.get(), error) == 3u);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const filter_all = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_all.get()), nullptr, error) == 0u);
        CHECK_MONGOAC_ERROR_OK(error);
    }

    SECTION("only matching documents") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 1}, {"x": 2}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter_x1 = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_delete_many(coll, nullptr, to_mongoac(filter_x1.get()), nullptr, error),
            &mongoac_delete_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        CHECK(mongoac_delete_result_get_deleted_count(result_owner.get(), error) == 2u);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const filter_x2 = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_x2.get()), nullptr, error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);
    }
}

TEST_CASE("delete_many_async", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_delete_many_async"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const future =
            make_unique(mongoac_collection_delete_many_async(nullptr, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null filter") {
        auto const future =
            make_unique(mongoac_collection_delete_many_async(coll, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};
        auto const future = make_unique(
            mongoac_collection_delete_many_async(coll, nullptr, {&bytes, 1u}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("basic") {
        auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const runtime = runtime_owner.get();

        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 1}, {"x": 1}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_delete_many_async(coll, nullptr, to_mongoac(filter.get()), nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const result = mongoac_future_get_delete_result(future, error);
        CHECK_MONGOAC_ERROR_OK(error);
        REQUIRE(result != nullptr);

        CHECK(mongoac_delete_result_get_deleted_count(result, error) == 3u);
        CHECK_MONGOAC_ERROR_OK(error);
    }
}

TEST_CASE("delete_one", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_delete_one"_sv, nullptr), &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const result = make_unique(
            mongoac_collection_delete_one(nullptr, nullptr, {}, nullptr, error), &mongoac_delete_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null filter") {
        auto const result = make_unique(
            mongoac_collection_delete_one(coll, nullptr, {}, nullptr, error), &mongoac_delete_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};
        auto const result = make_unique(
            mongoac_collection_delete_one(coll, nullptr, {&bytes, 1u}, nullptr, error), &mongoac_delete_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("no match") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_delete_one(coll, nullptr, to_mongoac(filter.get()), nullptr, error),
            &mongoac_delete_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        CHECK(mongoac_delete_result_get_deleted_count(result_owner.get(), error) == 0u);
        CHECK_MONGOAC_ERROR_OK(error);
    }

    SECTION("basic") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter_x2 = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_delete_one(coll, nullptr, to_mongoac(filter_x2.get()), nullptr, error),
            &mongoac_delete_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        CHECK(mongoac_delete_result_get_deleted_count(result_owner.get(), error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const filter_all = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_all.get()), nullptr, error) == 2u);
        CHECK_MONGOAC_ERROR_OK(error);
    }

    SECTION("only one of several matches") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 1}, {"x": 1}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_delete_one(coll, nullptr, to_mongoac(filter.get()), nullptr, error),
            &mongoac_delete_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        CHECK(mongoac_delete_result_get_deleted_count(result_owner.get(), error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);

        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter.get()), nullptr, error) == 2u);
        CHECK_MONGOAC_ERROR_OK(error);
    }
}

TEST_CASE("delete_one_async", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_delete_one_async"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const future =
            make_unique(mongoac_collection_delete_one_async(nullptr, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null filter") {
        auto const future =
            make_unique(mongoac_collection_delete_one_async(coll, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};
        auto const future = make_unique(
            mongoac_collection_delete_one_async(coll, nullptr, {&bytes, 1u}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("basic") {
        auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const runtime = runtime_owner.get();

        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter_x2 = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_delete_one_async(coll, nullptr, to_mongoac(filter_x2.get()), nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const result = mongoac_future_get_delete_result(future, error);
        CHECK_MONGOAC_ERROR_OK(error);
        REQUIRE(result != nullptr);

        CHECK(mongoac_delete_result_get_deleted_count(result, error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);
    }
}

TEST_CASE("find", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();

    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_find"_sv, nullptr), &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const cursor =
            make_unique(mongoac_collection_find(nullptr, nullptr, {}, nullptr, error), &mongoac_cursor_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(cursor == nullptr);
    }

    SECTION("null filter") {
        auto const cursor =
            make_unique(mongoac_collection_find(coll, nullptr, {}, nullptr, error), &mongoac_cursor_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(cursor == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};

        auto const cursor =
            make_unique(mongoac_collection_find(coll, nullptr, {&bytes, 1u}, nullptr, error), &mongoac_cursor_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(cursor == nullptr);
    }

    SECTION("none") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const cursor_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_find(coll, nullptr, to_mongoac(filter.get()), nullptr, error), &mongoac_cursor_destroy);
        REQUIRE_MONGOAC_ERROR_OK(error);
        auto const cursor = cursor_owner.get();

        auto const done = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);
        auto const idempotency = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);

        CHECK(done == nullptr);
        CHECK(idempotency == nullptr);
    }

    SECTION("basic") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"_id": 1}, {"_id": 2}, {"_id": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"_id": {"$lt": 3}})"_bson, &bson_destroy);

        auto const cursor_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_find(coll, nullptr, to_mongoac(filter.get()), nullptr, error), &mongoac_cursor_destroy);
        REQUIRE_MONGOAC_ERROR_OK(error);
        auto const cursor = cursor_owner.get();

        auto const doc1_owner = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);
        auto const doc2_owner = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);
        auto const done = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);

        CHECK(done == nullptr);

        auto const doc1 = REQUIRE_BSON_STATIC(doc1_owner);
        auto const doc2 = REQUIRE_BSON_STATIC(doc2_owner);

        auto const id1 = REQUIRE_BSON_ITER_FIND(doc1, "_id");
        auto const id2 = REQUIRE_BSON_ITER_FIND(doc2, "_id");

        // The order of documents is unspecified: "find" options (e.g. "sort") are not yet supported.
        auto const actual = std::set<std::int32_t>({bson_iter_int32(&id1), bson_iter_int32(&id2)});
        auto const expected = std::set<std::int32_t>({1, 2});
        CHECK(actual == expected);
    }
}

TEST_CASE("find_async", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();

    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_client_get_runtime(client), &mongoac_runtime_destroy);
    auto const runtime = runtime_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_find_async"_sv, nullptr), &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const future =
            make_unique(mongoac_collection_find_async(nullptr, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null filter") {
        auto const future =
            make_unique(mongoac_collection_find_async(coll, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};

        auto const future =
            make_unique(mongoac_collection_find_async(coll, nullptr, {&bytes, 1u}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("none") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_find_async(coll, nullptr, to_mongoac(filter.get()), nullptr), &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const cursor_view = mongoac_future_get_cursor(future, error);
        CHECK_MONGOAC_ERROR_OK(error);
        REQUIRE(cursor_view != nullptr);

        auto const cursor_owner = REQUIRE_MAKE_UNIQUE(mongoac_cursor_clone(cursor_view), &mongoac_cursor_destroy);
        auto const cursor = cursor_owner.get();

        auto const doc = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);
        CHECK(doc == nullptr);
    }

    SECTION("basic") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"_id": 1}, {"_id": 2}, {"_id": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"_id": {"$lt": 3}})"_bson, &bson_destroy);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_find_async(coll, nullptr, to_mongoac(filter.get()), nullptr), &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const cursor_view = mongoac_future_get_cursor(future, error);
        CHECK_MONGOAC_ERROR_OK(error);
        REQUIRE(cursor_view != nullptr);

        auto const cursor_owner = REQUIRE_MAKE_UNIQUE(mongoac_cursor_clone(cursor_view), &mongoac_cursor_destroy);
        auto const cursor = cursor_owner.get();

        auto const doc1_owner = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);
        auto const doc2_owner = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);
        auto const done = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);

        CHECK(done == nullptr);

        auto const doc1 = REQUIRE_BSON_STATIC(doc1_owner);
        auto const doc2 = REQUIRE_BSON_STATIC(doc2_owner);

        auto const id1 = REQUIRE_BSON_ITER_FIND(doc1, "_id");
        auto const id2 = REQUIRE_BSON_ITER_FIND(doc2, "_id");

        // The order of documents is unspecified: "find" options (e.g. "sort") are not yet supported.
        auto const actual = std::set<std::int32_t>({bson_iter_int32(&id1), bson_iter_int32(&id2)});
        auto const expected = std::set<std::int32_t>({1, 2});
        CHECK(actual == expected);
    }
}

TEST_CASE("replace_one", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_replace_one"_sv, nullptr), &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const replacement = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const result = make_unique(
            mongoac_collection_replace_one(nullptr, nullptr, {}, to_mongoac(replacement.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null filter") {
        auto const replacement = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const result = make_unique(
            mongoac_collection_replace_one(coll, nullptr, {}, to_mongoac(replacement.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null replacement") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const result = make_unique(
            mongoac_collection_replace_one(coll, nullptr, to_mongoac(filter.get()), {}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};
        auto const replacement = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const result = make_unique(
            mongoac_collection_replace_one(coll, nullptr, {&bytes, 1u}, to_mongoac(replacement.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid BSON replacement") {
        std::uint8_t const bytes = {};
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const result = make_unique(
            mongoac_collection_replace_one(coll, nullptr, to_mongoac(filter.get()), {&bytes, 1u}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid replacement document") {
        auto const filter = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);
        auto const replacement = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);

        auto const result = make_unique(
            mongoac_collection_replace_one(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(replacement.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_CATEGORY(error, MONGOAC_ERROR_CATEGORY_RUST);
        CHECK_MONGOAC_ERROR_MESSAGE_CONTAINS(error, "replacement document must not contain update modifiers");
        CHECK(result == nullptr);
    }

    SECTION("no match") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const replacement = REQUIRE_MAKE_UNIQUE(R"({"y": 1})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_replace_one(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(replacement.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 0u, 0u, error);
    }

    SECTION("basic") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1, "y": 2}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const replacement = REQUIRE_MAKE_UNIQUE(R"({"x": 10})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_replace_one(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(replacement.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 1u, 1u, error);

        auto const filter_x10 = REQUIRE_MAKE_UNIQUE(R"({"x": 10})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_x10.get()), nullptr, error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const filter_y2 = REQUIRE_MAKE_UNIQUE(R"({"y": 2})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_y2.get()), nullptr, error) == 0u);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const filter_all = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_all.get()), nullptr, error) == 3u);
        CHECK_MONGOAC_ERROR_OK(error);
    }

    SECTION("only one of several matches") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 1}, {"x": 1}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const replacement = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_replace_one(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(replacement.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 1u, 1u, error);

        auto const filter_x2 = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_x2.get()), nullptr, error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);

        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter.get()), nullptr, error) == 2u);
        CHECK_MONGOAC_ERROR_OK(error);
    }
}

TEST_CASE("replace_one_async", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_replace_one_async"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const replacement = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const future = make_unique(
            mongoac_collection_replace_one_async(nullptr, nullptr, {}, to_mongoac(replacement.get()), nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null filter") {
        auto const replacement = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const future = make_unique(
            mongoac_collection_replace_one_async(coll, nullptr, {}, to_mongoac(replacement.get()), nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null replacement") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const future = make_unique(
            mongoac_collection_replace_one_async(coll, nullptr, to_mongoac(filter.get()), {}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};
        auto const replacement = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const future = make_unique(
            mongoac_collection_replace_one_async(coll, nullptr, {&bytes, 1u}, to_mongoac(replacement.get()), nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON replacement") {
        std::uint8_t const bytes = {};
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const future = make_unique(
            mongoac_collection_replace_one_async(coll, nullptr, to_mongoac(filter.get()), {&bytes, 1u}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid replacement document") {
        auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const runtime = runtime_owner.get();

        auto const filter = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);
        auto const replacement = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_replace_one_async(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(replacement.get()), nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const result = mongoac_future_get_update_result(future, error);
        CHECK_MONGOAC_ERROR_CATEGORY(error, MONGOAC_ERROR_CATEGORY_RUST);
        CHECK_MONGOAC_ERROR_MESSAGE_CONTAINS(error, "replacement document must not contain update modifiers");
        CHECK(result == nullptr);
    }

    SECTION("basic") {
        auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const runtime = runtime_owner.get();

        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1, "y": 2}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const replacement = REQUIRE_MAKE_UNIQUE(R"({"x": 10})"_bson, &bson_destroy);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_replace_one_async(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(replacement.get()), nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const result = mongoac_future_get_update_result(future, error);
        CHECK_MONGOAC_ERROR_OK(error);
        REQUIRE(result != nullptr);

        check_update_result(result, 1u, 1u, error);
    }
}

TEST_CASE("update_many_document", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_update_many_document"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const result = make_unique(
            mongoac_collection_update_many_document(nullptr, nullptr, {}, to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null filter") {
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const result = make_unique(
            mongoac_collection_update_many_document(coll, nullptr, {}, to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null update") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const result = make_unique(
            mongoac_collection_update_many_document(coll, nullptr, to_mongoac(filter.get()), {}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const result = make_unique(
            mongoac_collection_update_many_document(
                coll, nullptr, {&bytes, 1u}, to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid BSON update") {
        std::uint8_t const bytes = {};
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const result = make_unique(
            mongoac_collection_update_many_document(
                coll, nullptr, to_mongoac(filter.get()), {&bytes, 1u}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid update document") {
        auto const filter = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const result = make_unique(
            mongoac_collection_update_many_document(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_CATEGORY(error, MONGOAC_ERROR_CATEGORY_RUST);
        CHECK_MONGOAC_ERROR_MESSAGE_CONTAINS(error, "update document must only contain update modifiers");
        CHECK(result == nullptr);
    }

    SECTION("empty update document") {
        auto const filter = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);
        auto const update = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);

        auto const result = make_unique(
            mongoac_collection_update_many_document(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_CATEGORY(error, MONGOAC_ERROR_CATEGORY_RUST);
        CHECK_MONGOAC_ERROR_MESSAGE_CONTAINS(error, "update document must not be empty");
        CHECK(result == nullptr);
    }

    SECTION("no match") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"y": 1}})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_many_document(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 0u, 0u, error);
    }

    SECTION("basic") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 4}})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_many_document(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 1u, 1u, error);

        auto const filter_x4 = REQUIRE_MAKE_UNIQUE(R"({"x": 4})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_x4.get()), nullptr, error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);
    }

    SECTION("all of several matches") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 1}, {"x": 1}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"y": 1}})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_many_document(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 3u, 3u, error);

        auto const filter_y1 = REQUIRE_MAKE_UNIQUE(R"({"y": 1})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_y1.get()), nullptr, error) == 3u);
        CHECK_MONGOAC_ERROR_OK(error);
    }

    SECTION("only matching documents") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 1}, {"x": 2}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter_x1 = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"y": 1}})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_many_document(
                coll, nullptr, to_mongoac(filter_x1.get()), to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 2u, 2u, error);

        auto const filter_y1 = REQUIRE_MAKE_UNIQUE(R"({"y": 1})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_y1.get()), nullptr, error) == 2u);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const filter_x2 = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_x2.get()), nullptr, error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);
    }
}

TEST_CASE("update_many_document_async", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_update_many_document_async"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const future = make_unique(
            mongoac_collection_update_many_document_async(nullptr, nullptr, {}, to_mongoac(update.get()), nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null filter") {
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const future = make_unique(
            mongoac_collection_update_many_document_async(coll, nullptr, {}, to_mongoac(update.get()), nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null update") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const future = make_unique(
            mongoac_collection_update_many_document_async(coll, nullptr, to_mongoac(filter.get()), {}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const future = make_unique(
            mongoac_collection_update_many_document_async(
                coll, nullptr, {&bytes, 1u}, to_mongoac(update.get()), nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON update") {
        std::uint8_t const bytes = {};
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const future = make_unique(
            mongoac_collection_update_many_document_async(
                coll, nullptr, to_mongoac(filter.get()), {&bytes, 1u}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid update document") {
        auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const runtime = runtime_owner.get();

        auto const filter = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_many_document_async(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(update.get()), nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const result = mongoac_future_get_update_result(future, error);
        CHECK_MONGOAC_ERROR_CATEGORY(error, MONGOAC_ERROR_CATEGORY_RUST);
        CHECK_MONGOAC_ERROR_MESSAGE_CONTAINS(error, "update document must only contain update modifiers");
        CHECK(result == nullptr);
    }

    SECTION("basic") {
        auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const runtime = runtime_owner.get();

        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 4}})"_bson, &bson_destroy);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_many_document_async(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(update.get()), nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const result = mongoac_future_get_update_result(future, error);
        CHECK_MONGOAC_ERROR_OK(error);
        REQUIRE(result != nullptr);

        check_update_result(result, 1u, 1u, error);
    }
}

TEST_CASE("update_many_pipeline", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_update_many_pipeline"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const result = make_unique(
            mongoac_collection_update_many_pipeline(
                nullptr, nullptr, {}, {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null filter") {
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const result = make_unique(
            mongoac_collection_update_many_pipeline(
                coll, nullptr, {}, {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null pipeline") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const result = make_unique(
            mongoac_collection_update_many_pipeline(coll, nullptr, to_mongoac(filter.get()), {}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null pipeline element") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get()), {}});

        auto const result = make_unique(
            mongoac_collection_update_many_pipeline(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const result = make_unique(
            mongoac_collection_update_many_pipeline(
                coll, nullptr, {&bytes, 1u}, {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid BSON pipeline element") {
        std::uint8_t const bytes = {};
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get()), {&bytes, 1u}});

        auto const result = make_unique(
            mongoac_collection_update_many_pipeline(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("no match") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"y": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_many_pipeline(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 0u, 0u, error);
    }

    SECTION("basic") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);
        auto const stage1 = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 4}})"_bson, &bson_destroy);
        auto const stage2 = REQUIRE_MAKE_UNIQUE(R"({"$set": {"z": 5}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage1.get()), to_mongoac(stage2.get())});

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_many_pipeline(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 1u, 1u, error);

        auto const filter_x4_z5 = REQUIRE_MAKE_UNIQUE(R"({"x": 4, "z": 5})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_x4_z5.get()), nullptr, error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);
    }

    SECTION("all of several matches") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 1}, {"x": 1}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"y": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_many_pipeline(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 3u, 3u, error);

        auto const filter_y1 = REQUIRE_MAKE_UNIQUE(R"({"y": 1})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_y1.get()), nullptr, error) == 3u);
        CHECK_MONGOAC_ERROR_OK(error);
    }

    SECTION("only matching documents") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 1}, {"x": 2}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter_x1 = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"y": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_many_pipeline(
                coll, nullptr, to_mongoac(filter_x1.get()), {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 2u, 2u, error);

        auto const filter_y1 = REQUIRE_MAKE_UNIQUE(R"({"y": 1})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_y1.get()), nullptr, error) == 2u);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const filter_x2 = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_x2.get()), nullptr, error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);
    }
}

TEST_CASE("update_many_pipeline_async", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_update_many_pipeline_async"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const future = make_unique(
            mongoac_collection_update_many_pipeline_async(
                nullptr, nullptr, {}, {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null filter") {
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const future = make_unique(
            mongoac_collection_update_many_pipeline_async(
                coll, nullptr, {}, {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null pipeline") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const future = make_unique(
            mongoac_collection_update_many_pipeline_async(coll, nullptr, to_mongoac(filter.get()), {}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null pipeline element") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get()), {}});

        auto const future = make_unique(
            mongoac_collection_update_many_pipeline_async(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const future = make_unique(
            mongoac_collection_update_many_pipeline_async(
                coll, nullptr, {&bytes, 1u}, {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON pipeline element") {
        std::uint8_t const bytes = {};
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get()), {&bytes, 1u}});

        auto const future = make_unique(
            mongoac_collection_update_many_pipeline_async(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("basic") {
        auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const runtime = runtime_owner.get();

        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);
        auto const stage1 = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 4}})"_bson, &bson_destroy);
        auto const stage2 = REQUIRE_MAKE_UNIQUE(R"({"$set": {"z": 5}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage1.get()), to_mongoac(stage2.get())});

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_many_pipeline_async(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const result = mongoac_future_get_update_result(future, error);
        CHECK_MONGOAC_ERROR_OK(error);
        REQUIRE(result != nullptr);

        check_update_result(result, 1u, 1u, error);
    }
}

TEST_CASE("update_one_document", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_update_one_document"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const result = make_unique(
            mongoac_collection_update_one_document(nullptr, nullptr, {}, to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null filter") {
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const result = make_unique(
            mongoac_collection_update_one_document(coll, nullptr, {}, to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null update") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const result = make_unique(
            mongoac_collection_update_one_document(coll, nullptr, to_mongoac(filter.get()), {}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const result = make_unique(
            mongoac_collection_update_one_document(
                coll, nullptr, {&bytes, 1u}, to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid BSON update") {
        std::uint8_t const bytes = {};
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const result = make_unique(
            mongoac_collection_update_one_document(
                coll, nullptr, to_mongoac(filter.get()), {&bytes, 1u}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid update document") {
        auto const filter = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const result = make_unique(
            mongoac_collection_update_one_document(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_CATEGORY(error, MONGOAC_ERROR_CATEGORY_RUST);
        CHECK_MONGOAC_ERROR_MESSAGE_CONTAINS(error, "update document must only contain update modifiers");
        CHECK(result == nullptr);
    }

    SECTION("empty update document") {
        auto const filter = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);
        auto const update = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);

        auto const result = make_unique(
            mongoac_collection_update_one_document(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_CATEGORY(error, MONGOAC_ERROR_CATEGORY_RUST);
        CHECK_MONGOAC_ERROR_MESSAGE_CONTAINS(error, "update document must not be empty");
        CHECK(result == nullptr);
    }

    SECTION("no match") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"y": 1}})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_one_document(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 0u, 0u, error);
    }

    SECTION("basic") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 4}})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_one_document(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 1u, 1u, error);

        auto const filter_x4 = REQUIRE_MAKE_UNIQUE(R"({"x": 4})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_x4.get()), nullptr, error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);
    }

    SECTION("only one of several matches") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 1}, {"x": 1}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"y": 1}})"_bson, &bson_destroy);

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_one_document(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(update.get()), nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 1u, 1u, error);

        auto const filter_y1 = REQUIRE_MAKE_UNIQUE(R"({"y": 1})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_y1.get()), nullptr, error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);
    }
}

TEST_CASE("update_one_document_async", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_update_one_document_async"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const future = make_unique(
            mongoac_collection_update_one_document_async(nullptr, nullptr, {}, to_mongoac(update.get()), nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null filter") {
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const future = make_unique(
            mongoac_collection_update_one_document_async(coll, nullptr, {}, to_mongoac(update.get()), nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null update") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const future = make_unique(
            mongoac_collection_update_one_document_async(coll, nullptr, to_mongoac(filter.get()), {}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const future = make_unique(
            mongoac_collection_update_one_document_async(
                coll, nullptr, {&bytes, 1u}, to_mongoac(update.get()), nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON update") {
        std::uint8_t const bytes = {};
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const future = make_unique(
            mongoac_collection_update_one_document_async(
                coll, nullptr, to_mongoac(filter.get()), {&bytes, 1u}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid update document") {
        auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const runtime = runtime_owner.get();

        auto const filter = REQUIRE_MAKE_UNIQUE("{}"_bson, &bson_destroy);
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_one_document_async(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(update.get()), nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const result = mongoac_future_get_update_result(future, error);
        CHECK_MONGOAC_ERROR_CATEGORY(error, MONGOAC_ERROR_CATEGORY_RUST);
        CHECK_MONGOAC_ERROR_MESSAGE_CONTAINS(error, "update document must only contain update modifiers");
        CHECK(result == nullptr);
    }

    SECTION("basic") {
        auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const runtime = runtime_owner.get();

        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);
        auto const update = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 4}})"_bson, &bson_destroy);

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_one_document_async(
                coll, nullptr, to_mongoac(filter.get()), to_mongoac(update.get()), nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const result = mongoac_future_get_update_result(future, error);
        CHECK_MONGOAC_ERROR_OK(error);
        REQUIRE(result != nullptr);

        check_update_result(result, 1u, 1u, error);
    }
}

TEST_CASE("update_one_pipeline", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_update_one_pipeline"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const result = make_unique(
            mongoac_collection_update_one_pipeline(
                nullptr, nullptr, {}, {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null filter") {
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const result = make_unique(
            mongoac_collection_update_one_pipeline(
                coll, nullptr, {}, {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null pipeline") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const result = make_unique(
            mongoac_collection_update_one_pipeline(coll, nullptr, to_mongoac(filter.get()), {}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("null pipeline element") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get()), {}});

        auto const result = make_unique(
            mongoac_collection_update_one_pipeline(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const result = make_unique(
            mongoac_collection_update_one_pipeline(
                coll, nullptr, {&bytes, 1u}, {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("invalid BSON pipeline element") {
        std::uint8_t const bytes = {};
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get()), {&bytes, 1u}});

        auto const result = make_unique(
            mongoac_collection_update_one_pipeline(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(result == nullptr);
    }

    SECTION("no match") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"y": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_one_pipeline(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 0u, 0u, error);
    }

    SECTION("basic") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);
        auto const stage1 = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 4}})"_bson, &bson_destroy);
        auto const stage2 = REQUIRE_MAKE_UNIQUE(R"({"$set": {"z": 5}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage1.get()), to_mongoac(stage2.get())});

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_one_pipeline(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 1u, 1u, error);

        auto const filter_x4_z5 = REQUIRE_MAKE_UNIQUE(R"({"x": 4, "z": 5})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_x4_z5.get()), nullptr, error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);
    }

    SECTION("only one of several matches") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 1}, {"x": 1}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"y": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const result_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_one_pipeline(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_update_result_destroy);
        CHECK_MONGOAC_ERROR_OK(error);

        check_update_result(result_owner.get(), 1u, 1u, error);

        auto const filter_y1 = REQUIRE_MAKE_UNIQUE(R"({"y": 1})"_bson, &bson_destroy);
        CHECK(mongoac_collection_count_documents(coll, nullptr, to_mongoac(filter_y1.get()), nullptr, error) == 1u);
        CHECK_MONGOAC_ERROR_OK(error);
    }
}

TEST_CASE("update_one_pipeline_async", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_update_one_pipeline_async"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    // Start from a known state.
    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const future = make_unique(
            mongoac_collection_update_one_pipeline_async(
                nullptr, nullptr, {}, {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null filter") {
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const future = make_unique(
            mongoac_collection_update_one_pipeline_async(
                coll, nullptr, {}, {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null pipeline") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);

        auto const future = make_unique(
            mongoac_collection_update_one_pipeline_async(coll, nullptr, to_mongoac(filter.get()), {}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null pipeline element") {
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get()), {}});

        auto const future = make_unique(
            mongoac_collection_update_one_pipeline_async(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON filter") {
        std::uint8_t const bytes = {};
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get())});

        auto const future = make_unique(
            mongoac_collection_update_one_pipeline_async(
                coll, nullptr, {&bytes, 1u}, {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON pipeline element") {
        std::uint8_t const bytes = {};
        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 1})"_bson, &bson_destroy);
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get()), {&bytes, 1u}});

        auto const future = make_unique(
            mongoac_collection_update_one_pipeline_async(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("basic") {
        auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_collection_get_runtime(coll), &mongoac_runtime_destroy);
        auto const runtime = runtime_owner.get();

        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"x": 1}, {"x": 2}, {"x": 3}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const filter = REQUIRE_MAKE_UNIQUE(R"({"x": 2})"_bson, &bson_destroy);
        auto const stage1 = REQUIRE_MAKE_UNIQUE(R"({"$set": {"x": 4}})"_bson, &bson_destroy);
        auto const stage2 = REQUIRE_MAKE_UNIQUE(R"({"$set": {"z": 5}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage1.get()), to_mongoac(stage2.get())});

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_update_one_pipeline_async(
                coll, nullptr, to_mongoac(filter.get()), {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();
        REQUIRE(future != nullptr);

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const result = mongoac_future_get_update_result(future, error);
        CHECK_MONGOAC_ERROR_OK(error);
        REQUIRE(result != nullptr);

        check_update_result(result, 1u, 1u, error);
    }
}

TEST_CASE("aggregate", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_aggregate"_sv, nullptr), &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const cursor =
            make_unique(mongoac_collection_aggregate(nullptr, nullptr, {}, nullptr, error), &mongoac_cursor_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(cursor == nullptr);
    }

    SECTION("null pipeline") {
        auto const cursor =
            make_unique(mongoac_collection_aggregate(coll, nullptr, {}, nullptr, error), &mongoac_cursor_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(cursor == nullptr);
    }

    SECTION("null pipeline element") {
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$match": {"_id": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get()), {}});

        auto const cursor = make_unique(
            mongoac_collection_aggregate(coll, nullptr, {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_cursor_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(cursor == nullptr);
    }

    SECTION("invalid BSON pipeline element") {
        std::uint8_t const bytes = {};
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$match": {"_id": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get()), {&bytes, 1u}});

        auto const cursor = make_unique(
            mongoac_collection_aggregate(coll, nullptr, {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_cursor_destroy);
        CHECK_MONGOAC_ERROR_INVALID_ARGUMENT(error);
        CHECK(cursor == nullptr);
    }

    SECTION("none") {
        auto const match = REQUIRE_MAKE_UNIQUE(R"({"$match": {"_id": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(match.get())});

        auto const cursor_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_aggregate(coll, nullptr, {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_cursor_destroy);
        CHECK_MONGOAC_ERROR_OK(error);
        auto const cursor = cursor_owner.get();
        REQUIRE(cursor != nullptr);

        auto const doc_owner = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);
        CHECK(doc_owner == nullptr);
    }

    SECTION("basic") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"_id": 3}, {"_id": 1}, {"_id": 2}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const set = REQUIRE_MAKE_UNIQUE(R"({"$set": {"matched": {"$lt": ["$_id", 3]}}})"_bson, &bson_destroy);
        auto const match = REQUIRE_MAKE_UNIQUE(R"({"$match": {"matched": true}})"_bson, &bson_destroy);
        auto const sort = REQUIRE_MAKE_UNIQUE(R"({"$sort": {"_id": 1}})"_bson, &bson_destroy);
        auto const pipeline =
            to_array<mongoac_bson_view_t>({to_mongoac(set.get()), to_mongoac(match.get()), to_mongoac(sort.get())});

        auto const cursor_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_aggregate(coll, nullptr, {pipeline.data(), pipeline.size()}, nullptr, error),
            &mongoac_cursor_destroy);
        CHECK_MONGOAC_ERROR_OK(error);
        auto const cursor = cursor_owner.get();
        REQUIRE(cursor != nullptr);

        auto const doc1_owner = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);
        auto const doc2_owner = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);
        auto const done = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);
        auto const idempotency = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);

        auto const doc1 = REQUIRE_BSON_STATIC(doc1_owner);
        auto const doc2 = REQUIRE_BSON_STATIC(doc2_owner);

        auto const id1 = REQUIRE_BSON_ITER_FIND(doc1, "_id");
        auto const id2 = REQUIRE_BSON_ITER_FIND(doc2, "_id");

        CHECK(bson_iter_int32(&id1) == 1);
        CHECK(bson_iter_int32(&id2) == 2);

        CHECK(done == nullptr);
        CHECK(idempotency == nullptr);
    }
}

TEST_CASE("aggregate_async", "[mongoac][collection]") {
    auto const error_owner = REQUIRE_MAKE_UNIQUE(mongoac_error_new(), &mongoac_error_destroy);
    auto const error = error_owner.get();
    auto const client_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_client_new_with_uri_str(default_uri(), nullptr), &mongoac_client_destroy);
    auto const client = client_owner.get();
    auto const runtime_owner = REQUIRE_MAKE_UNIQUE(mongoac_client_get_runtime(client), &mongoac_runtime_destroy);
    auto const runtime = runtime_owner.get();
    auto const db_owner = REQUIRE_MAKE_UNIQUE(
        mongoac_client_get_database(client, "mongoac_collection_aggregate_async"_sv, nullptr),
        &mongoac_database_destroy);
    auto const db = db_owner.get();
    auto const coll_owner =
        REQUIRE_MAKE_UNIQUE(mongoac_database_get_collection(db, "coll"_sv, nullptr), &mongoac_collection_destroy);
    auto const coll = coll_owner.get();

    mongoac_database_drop(db, nullptr, nullptr, error);
    REQUIRE_MONGOAC_ERROR_OK(error);

    SECTION("null collection") {
        auto const future =
            make_unique(mongoac_collection_aggregate_async(nullptr, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null pipeline") {
        auto const future =
            make_unique(mongoac_collection_aggregate_async(coll, nullptr, {}, nullptr), &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("null pipeline element") {
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$match": {"_id": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get()), {}});

        auto const future = make_unique(
            mongoac_collection_aggregate_async(coll, nullptr, {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("invalid BSON pipeline element") {
        std::uint8_t const bytes = {};
        auto const stage = REQUIRE_MAKE_UNIQUE(R"({"$match": {"_id": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(stage.get()), {&bytes, 1u}});

        auto const future = make_unique(
            mongoac_collection_aggregate_async(coll, nullptr, {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        CHECK(future == nullptr);
    }

    SECTION("none") {
        auto const match = REQUIRE_MAKE_UNIQUE(R"({"$match": {"_id": 1}})"_bson, &bson_destroy);
        auto const pipeline = to_array<mongoac_bson_view_t>({to_mongoac(match.get())});

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_aggregate_async(coll, nullptr, {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const cursor = mongoac_future_get_cursor(future, error);
        CHECK_MONGOAC_ERROR_OK(error);
        REQUIRE(cursor != nullptr);

        auto const owned_owner = REQUIRE_MAKE_UNIQUE(mongoac_cursor_clone(cursor), &mongoac_cursor_destroy);
        auto const owned = owned_owner.get();

        auto const doc_owner = from_mongoac(mongoac_cursor_next(owned, error));
        CHECK_MONGOAC_ERROR_OK(error);
        CHECK(doc_owner == nullptr);
    }

    SECTION("basic") {
        auto const insert = REQUIRE_MAKE_UNIQUE(
            R"({"insert": "coll", "documents": [{"_id": 3}, {"_id": 1}, {"_id": 2}]})"_bson, &bson_destroy);

        (void)from_mongoac(mongoac_database_run_command(db, nullptr, to_mongoac(insert.get()), nullptr, error));
        REQUIRE_MONGOAC_ERROR_OK(error);

        auto const set = REQUIRE_MAKE_UNIQUE(R"({"$set": {"matched": {"$lt": ["$_id", 3]}}})"_bson, &bson_destroy);
        auto const match = REQUIRE_MAKE_UNIQUE(R"({"$match": {"matched": true}})"_bson, &bson_destroy);
        auto const sort = REQUIRE_MAKE_UNIQUE(R"({"$sort": {"_id": 1}})"_bson, &bson_destroy);
        auto const pipeline =
            to_array<mongoac_bson_view_t>({to_mongoac(set.get()), to_mongoac(match.get()), to_mongoac(sort.get())});

        auto const future_owner = REQUIRE_MAKE_UNIQUE(
            mongoac_collection_aggregate_async(coll, nullptr, {pipeline.data(), pipeline.size()}, nullptr),
            &mongoac_future_destroy);
        auto const future = future_owner.get();

        mongoac_runtime_block_on(runtime, future, error);
        CHECK_MONGOAC_ERROR_OK(error);

        auto const cursor_view = mongoac_future_get_cursor(future, error);
        CHECK_MONGOAC_ERROR_OK(error);
        REQUIRE(cursor_view != nullptr);

        auto const cursor_owner = REQUIRE_MAKE_UNIQUE(mongoac_cursor_clone(cursor_view), &mongoac_cursor_destroy);
        auto const cursor = cursor_owner.get();

        auto const doc1_owner = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);
        auto const doc2_owner = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);
        auto const done = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);
        auto const idempotency = from_mongoac(mongoac_cursor_next(cursor, error));
        CHECK_MONGOAC_ERROR_OK(error);

        auto const doc1 = REQUIRE_BSON_STATIC(doc1_owner);
        auto const doc2 = REQUIRE_BSON_STATIC(doc2_owner);

        auto const id1 = REQUIRE_BSON_ITER_FIND(doc1, "_id");
        auto const id2 = REQUIRE_BSON_ITER_FIND(doc2, "_id");

        CHECK(bson_iter_int32(&id1) == 1);
        CHECK(bson_iter_int32(&id2) == 2);

        CHECK(done == nullptr);
        CHECK(idempotency == nullptr);
    }
}
