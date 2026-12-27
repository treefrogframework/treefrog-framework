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

use crate::aggregate_options::AggregateOptionsT;
use crate::bson::{BsonT, BsonViewArrayT, BsonViewT};
use crate::client::ClientT;
use crate::client_session::ClientSessionT;
use crate::collection_options::CollectionOptionsT;
use crate::count_options::CountOptionsT;
use crate::cursor::CursorT;
use crate::delete_options::DeleteOptionsT;
use crate::delete_result::DeleteResultT;
use crate::drop_collection_options::DropCollectionOptionsT;
use crate::error::ErrorT;
use crate::estimated_document_count_options::EstimatedDocumentCountOptionsT;
use crate::find_one_options::FindOneOptionsT;
use crate::find_options::FindOptionsT;
use crate::future::FutureT;
use crate::insert_many_options::InsertManyOptionsT;
use crate::insert_many_result::InsertManyResultT;
use crate::insert_one_options::InsertOneOptionsT;
use crate::insert_one_result::InsertOneResultT;
use crate::private::macros::*;
use crate::replace_options::ReplaceOptionsT;
use crate::runtime::{RuntimeAware, RuntimeT};
use crate::string::StringViewT;
use crate::update_options::UpdateOptionsT;
use crate::update_result::UpdateResultT;

use mongodb::Collection;
use mongodb::bson::{Document, RawDocument, RawDocumentBuf};
use mongodb::options::{
    AggregateOptions, CountOptions, DeleteOptions, DropCollectionOptions,
    EstimatedDocumentCountOptions, FindOneOptions, FindOptions, InsertManyOptions,
    InsertOneOptions, ReplaceOptions, UpdateModifications, UpdateOptions,
};
use mongodb::results::{DeleteResult, InsertManyResult, InsertOneResult, UpdateResult};

#[derive(Clone)]
pub struct CollectionT {
    inner: Collection<RawDocumentBuf>,
    runtime: RuntimeT,
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_destroy(coll: *mut CollectionT) {
    safe_drop!(coll);
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_clone(coll: *const CollectionT) -> *mut CollectionT {
    safe_into_raw!(safe_as_ref!(coll).clone())
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_get_client(coll: *const CollectionT) -> *mut ClientT {
    safe_into_raw!(safe_as_ref!(coll).get_client())
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_get_name(coll: *const CollectionT) -> StringViewT {
    safe_as_ref!(coll).get_name().into()
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_aggregate(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    pipeline: BsonViewArrayT,
    options: *const AggregateOptionsT,
    error: *mut ErrorT,
) -> *mut CursorT {
    let error = safe_optional_error_as_mut!(error);
    let coll = safe_as_ref_with_error!(coll, error);
    let session = safe_optional_as_mut!(session);
    let pipeline = safe_bson_view_array_with_error!(pipeline, error);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(safe_result!(
        coll.aggregate(session, pipeline, options),
        error
    ))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_aggregate_async(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    pipeline: BsonViewArrayT,
    options: *const AggregateOptionsT,
) -> *mut FutureT {
    let coll = safe_as_ref!(coll);
    let session = safe_optional_as_mut!(session);
    let pipeline = safe_bson_view_array!(pipeline);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(coll.aggregate_async(session, pipeline, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_count_documents(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    options: *const CountOptionsT,
    error: *mut ErrorT,
) -> u64 {
    let error = safe_optional_error_as_mut!(error);
    let coll = safe_as_ref_with_error!(coll, error);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view_with_error!(filter, error);
    let options = safe_optional_as_ref!(options);

    safe_result!(coll.count_documents(session, filter, options), error)
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_count_documents_async(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    options: *const CountOptionsT,
) -> *mut FutureT {
    let coll = safe_as_ref!(coll);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view!(filter);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(coll.count_documents_async(session, filter, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_delete_many(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    options: *const DeleteOptionsT,
    error: *mut ErrorT,
) -> *mut DeleteResultT {
    let error = safe_optional_error_as_mut!(error);
    let coll = safe_as_ref_with_error!(coll, error);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view_with_error!(filter, error);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(safe_result!(coll.delete_many(session, filter, options), error).into())
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_delete_many_async(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    options: *const DeleteOptionsT,
) -> *mut FutureT {
    let coll = safe_as_ref!(coll);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view!(filter);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(coll.delete_many_async(session, filter, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_delete_one(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    options: *const DeleteOptionsT,
    error: *mut ErrorT,
) -> *mut DeleteResultT {
    let error = safe_optional_error_as_mut!(error);
    let coll = safe_as_ref_with_error!(coll, error);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view_with_error!(filter, error);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(safe_result!(coll.delete_one(session, filter, options), error).into())
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_delete_one_async(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    options: *const DeleteOptionsT,
) -> *mut FutureT {
    let coll = safe_as_ref!(coll);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view!(filter);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(coll.delete_one_async(session, filter, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_drop(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    options: *const DropCollectionOptionsT,
    error: *mut ErrorT,
) {
    let error = safe_optional_error_as_mut!(error);
    let coll = safe_as_ref_with_error!(coll, error);
    let session = safe_optional_as_mut!(session);
    let options = safe_optional_as_ref!(options);

    safe_result!(coll.drop(session, options), error);
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_drop_async(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    options: *const DropCollectionOptionsT,
) -> *mut FutureT {
    let coll = safe_as_ref!(coll);
    let session = safe_optional_as_mut!(session);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(coll.drop_async(session, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_estimated_document_count(
    coll: *const CollectionT,
    options: *const EstimatedDocumentCountOptionsT,
    error: *mut ErrorT,
) -> u64 {
    let error = safe_optional_error_as_mut!(error);
    let coll = safe_as_ref_with_error!(coll, error);
    let options = safe_optional_as_ref!(options);

    safe_result!(coll.estimated_document_count(options), error)
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_estimated_document_count_async(
    coll: *const CollectionT,
    options: *const EstimatedDocumentCountOptionsT,
) -> *mut FutureT {
    let coll = safe_as_ref!(coll);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(coll.estimated_document_count_async(options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_find(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    options: *const FindOptionsT,
    error: *mut ErrorT,
) -> *mut CursorT {
    let error = safe_optional_error_as_mut!(error);
    let coll = safe_as_ref_with_error!(coll, error);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view_with_error!(filter, error);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(safe_result!(coll.find(session, filter, options), error))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_find_async(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    options: *const FindOptionsT,
) -> *mut FutureT {
    let coll = safe_as_ref!(coll);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view!(filter);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(coll.find_async(session, filter, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_find_one(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    options: *const FindOneOptionsT,
    error: *mut ErrorT,
) -> BsonT {
    let error = safe_optional_error_as_mut!(error);
    let coll = safe_as_ref_with_error!(coll, error);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view_with_error!(filter, error);
    let options = safe_optional_as_ref!(options);

    safe_result!(coll.find_one(session, filter, options), error)
        .map(Into::into)
        .unwrap_or_default()
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_find_one_async(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    options: *const FindOneOptionsT,
) -> *mut FutureT {
    let coll = safe_as_ref!(coll);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view!(filter);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(coll.find_one_async(session, filter, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_insert_many(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    docs: BsonViewArrayT,
    options: *const InsertManyOptionsT,
    error: *mut ErrorT,
) -> *mut InsertManyResultT {
    let error = safe_optional_error_as_mut!(error);
    let coll = safe_as_ref_with_error!(coll, error);
    let session = safe_optional_as_mut!(session);
    let docs = safe_bson_view_array_with_error!(docs, error);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(safe_result!(coll.insert_many(session, docs, options), error).into())
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_insert_many_async(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    docs: BsonViewArrayT,
    options: *const InsertManyOptionsT,
) -> *mut FutureT {
    let coll = safe_as_ref!(coll);
    let session = safe_optional_as_mut!(session);
    let docs = safe_bson_view_array!(docs);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(coll.insert_many_async(session, docs, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_insert_one(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    doc: BsonViewT,
    options: *const InsertOneOptionsT,
    error: *mut ErrorT,
) -> *mut InsertOneResultT {
    let error = safe_optional_error_as_mut!(error);
    let coll = safe_as_ref_with_error!(coll, error);
    let session = safe_optional_as_mut!(session);
    let doc = safe_bson_view_with_error!(doc, error);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(safe_result!(coll.insert_one(session, doc, options), error).into())
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_insert_one_async(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    doc: BsonViewT,
    options: *const InsertOneOptionsT,
) -> *mut FutureT {
    let coll = safe_as_ref!(coll);
    let session = safe_optional_as_mut!(session);
    let doc = safe_bson_view!(doc);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(coll.insert_one_async(session, doc, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_replace_one(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    replacement: BsonViewT,
    options: *const ReplaceOptionsT,
    error: *mut ErrorT,
) -> *mut UpdateResultT {
    let error = safe_optional_error_as_mut!(error);
    let coll = safe_as_ref_with_error!(coll, error);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view_with_error!(filter, error);
    let replacement = safe_bson_view_with_error!(replacement, error);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(
        safe_result!(
            coll.replace_one(session, filter, replacement, options),
            error
        )
        .into()
    )
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_replace_one_async(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    replacement: BsonViewT,
    options: *const ReplaceOptionsT,
) -> *mut FutureT {
    let coll = safe_as_ref!(coll);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view!(filter);
    let replacement = safe_bson_view!(replacement);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(coll.replace_one_async(session, filter, replacement, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_update_many_document(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    update: BsonViewT,
    options: *const UpdateOptionsT,
    error: *mut ErrorT,
) -> *mut UpdateResultT {
    let error = safe_optional_error_as_mut!(error);
    let coll = safe_as_ref_with_error!(coll, error);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view_with_error!(filter, error);
    let update = safe_bson_view_with_error!(update, error);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(
        safe_result!(
            coll.update_many_document(session, filter, update, options),
            error
        )
        .into()
    )
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_update_many_document_async(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    update: BsonViewT,
    options: *const UpdateOptionsT,
) -> *mut FutureT {
    let coll = safe_as_ref!(coll);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view!(filter);
    let update = safe_bson_view!(update);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(coll.update_many_document_async(session, filter, update, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_update_many_pipeline(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    pipeline: BsonViewArrayT,
    options: *const UpdateOptionsT,
    error: *mut ErrorT,
) -> *mut UpdateResultT {
    let error = safe_optional_error_as_mut!(error);
    let coll = safe_as_ref_with_error!(coll, error);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view_with_error!(filter, error);
    let pipeline = safe_bson_view_array_with_error!(pipeline, error);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(
        safe_result!(
            coll.update_many_pipeline(session, filter, pipeline, options),
            error
        )
        .into()
    )
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_update_many_pipeline_async(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    pipeline: BsonViewArrayT,
    options: *const UpdateOptionsT,
) -> *mut FutureT {
    let coll = safe_as_ref!(coll);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view!(filter);
    let pipeline = safe_bson_view_array!(pipeline);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(coll.update_many_pipeline_async(session, filter, pipeline, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_update_one_document(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    update: BsonViewT,
    options: *const UpdateOptionsT,
    error: *mut ErrorT,
) -> *mut UpdateResultT {
    let error = safe_optional_error_as_mut!(error);
    let coll = safe_as_ref_with_error!(coll, error);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view_with_error!(filter, error);
    let update = safe_bson_view_with_error!(update, error);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(
        safe_result!(
            coll.update_one_document(session, filter, update, options),
            error
        )
        .into()
    )
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_update_one_document_async(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    update: BsonViewT,
    options: *const UpdateOptionsT,
) -> *mut FutureT {
    let coll = safe_as_ref!(coll);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view!(filter);
    let update = safe_bson_view!(update);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(coll.update_one_document_async(session, filter, update, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_update_one_pipeline(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    pipeline: BsonViewArrayT,
    options: *const UpdateOptionsT,
    error: *mut ErrorT,
) -> *mut UpdateResultT {
    let error = safe_optional_error_as_mut!(error);
    let coll = safe_as_ref_with_error!(coll, error);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view_with_error!(filter, error);
    let pipeline = safe_bson_view_array_with_error!(pipeline, error);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(
        safe_result!(
            coll.update_one_pipeline(session, filter, pipeline, options),
            error
        )
        .into()
    )
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_update_one_pipeline_async(
    coll: *const CollectionT,
    session: *mut ClientSessionT,
    filter: BsonViewT,
    pipeline: BsonViewArrayT,
    options: *const UpdateOptionsT,
) -> *mut FutureT {
    let coll = safe_as_ref!(coll);
    let session = safe_optional_as_mut!(session);
    let filter = safe_bson_view!(filter);
    let pipeline = safe_bson_view_array!(pipeline);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(coll.update_one_pipeline_async(session, filter, pipeline, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_get_runtime(coll: *const CollectionT) -> *mut RuntimeT {
    safe_into_raw!(safe_as_ref!(coll).get_runtime())
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_collection_get_runtime_address(coll: *const CollectionT) -> usize {
    safe_as_ref!(coll).get_runtime_address()
}

impl CollectionT {
    #[must_use]
    pub(crate) fn new(
        db: &mongodb::Database,
        runtime: RuntimeT,
        name: &str,
        options: Option<&CollectionOptionsT>,
    ) -> Self {
        let coll = match options {
            Some(options) => db.collection_with_options::<RawDocumentBuf>(name, options.into()),
            None => db.collection::<RawDocumentBuf>(name),
        };

        CollectionT {
            inner: coll,
            runtime,
        }
    }

    #[must_use]
    fn get_client(&self) -> ClientT {
        ClientT::new_from_client(self.inner.client(), &self.runtime)
    }

    #[must_use]
    fn get_name(&self) -> &str {
        self.inner.name()
    }

    fn aggregate(
        &self,
        session: Option<&mut ClientSessionT>,
        pipeline: Vec<&RawDocument>,
        options: Option<&AggregateOptionsT>,
    ) -> Result<CursorT, ErrorT> {
        let pipeline = pipeline
            .into_iter()
            .map(Document::try_from)
            .collect::<Result<Vec<_>, _>>()?;

        self.runtime.block_on(async {
            cursor_session_op!(
                self.inner
                    .aggregate(pipeline)
                    .with_type::<RawDocumentBuf>()
                    .with_options(options.map(Into::into)),
                session,
                self.runtime.downgrade()
            )
        })
    }

    fn aggregate_async(
        &self,
        session: Option<&mut ClientSessionT>,
        pipeline: Vec<&RawDocument>,
        options: Option<&AggregateOptionsT>,
    ) -> FutureT {
        let coll = self.inner.clone();
        let runtime = self.runtime.downgrade();
        let session = session.map(|s| s.clone());
        let pipeline = pipeline
            .into_iter()
            .map(ToOwned::to_owned)
            .collect::<Vec<_>>();
        let options: Option<AggregateOptions> = options.map(Into::into);

        self.spawn::<CursorT>(async move {
            let pipeline = pipeline
                .into_iter()
                .map(Document::try_from)
                .collect::<Result<Vec<_>, _>>()?;

            cursor_session_op!(
                coll.aggregate(pipeline)
                    .with_type::<RawDocumentBuf>()
                    .with_options(options),
                session,
                runtime
            )
        })
    }

    fn count_documents(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        options: Option<&CountOptionsT>,
    ) -> Result<u64, ErrorT> {
        self.runtime.block_on(async {
            let filter = Document::try_from(filter)?;

            session_op!(
                self.inner
                    .count_documents(filter)
                    .with_options(options.map(Into::into)),
                session
            )
        })
    }

    fn count_documents_async(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        options: Option<&CountOptionsT>,
    ) -> FutureT {
        let coll = self.inner.clone();
        let session = session.map(|s| s.clone());
        let filter = filter.to_owned();
        let options: Option<CountOptions> = options.map(Into::into);

        self.spawn::<u64>(async move {
            let filter = Document::try_from(filter)?;

            session_op!(coll.count_documents(filter).with_options(options), session)
        })
    }

    fn delete_many(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        options: Option<&DeleteOptionsT>,
    ) -> Result<DeleteResult, ErrorT> {
        self.runtime.block_on(async {
            let filter = Document::try_from(filter)?;

            session_op!(
                self.inner
                    .delete_many(filter)
                    .with_options(options.map(Into::into)),
                session
            )
        })
    }

    fn delete_many_async(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        options: Option<&DeleteOptionsT>,
    ) -> FutureT {
        let coll = self.inner.clone();
        let session = session.map(|s| s.clone());
        let filter = filter.to_owned();
        let options: Option<DeleteOptions> = options.map(Into::into);

        self.spawn::<DeleteResult>(async move {
            let filter = Document::try_from(filter)?;

            session_op!(coll.delete_many(filter).with_options(options), session)
        })
    }

    fn delete_one(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        options: Option<&DeleteOptionsT>,
    ) -> Result<DeleteResult, ErrorT> {
        self.runtime.block_on(async {
            let filter = Document::try_from(filter)?;

            session_op!(
                self.inner
                    .delete_one(filter)
                    .with_options(options.map(Into::into)),
                session
            )
        })
    }

    fn delete_one_async(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        options: Option<&DeleteOptionsT>,
    ) -> FutureT {
        let coll = self.inner.clone();
        let session = session.map(|s| s.clone());
        let filter = filter.to_owned();
        let options: Option<DeleteOptions> = options.map(Into::into);

        self.spawn::<DeleteResult>(async move {
            let filter = Document::try_from(filter)?;

            session_op!(coll.delete_one(filter).with_options(options), session)
        })
    }

    fn drop(
        &self,
        session: Option<&mut ClientSessionT>,
        options: Option<&DropCollectionOptionsT>,
    ) -> Result<(), ErrorT> {
        self.runtime.block_on(async {
            session_op!(
                self.inner.drop().with_options(options.map(Into::into)),
                session
            )
        })
    }

    fn drop_async(
        &self,
        session: Option<&mut ClientSessionT>,
        options: Option<&DropCollectionOptionsT>,
    ) -> FutureT {
        let coll = self.inner.clone();
        let session = session.map(|s| s.clone());
        let options: Option<DropCollectionOptions> = options.map(Into::into);

        self.spawn::<()>(async move { session_op!(coll.drop().with_options(options), session) })
    }

    fn estimated_document_count(
        &self,
        options: Option<&EstimatedDocumentCountOptionsT>,
    ) -> Result<u64, ErrorT> {
        self.runtime.block_on(async {
            self.inner
                .estimated_document_count()
                .with_options(options.map(Into::into))
                .await
                .map_err(ErrorT::from)
        })
    }

    fn estimated_document_count_async(
        &self,
        options: Option<&EstimatedDocumentCountOptionsT>,
    ) -> FutureT {
        let coll = self.inner.clone();
        let options: Option<EstimatedDocumentCountOptions> = options.map(Into::into);

        self.spawn::<u64>(async move {
            coll.estimated_document_count()
                .with_options(options)
                .await
                .map_err(ErrorT::from)
        })
    }

    fn find(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        options: Option<&FindOptionsT>,
    ) -> Result<CursorT, ErrorT> {
        self.runtime.block_on(async {
            let filter = Document::try_from(filter)?;

            cursor_session_op!(
                self.inner
                    .find(filter)
                    .with_options(options.map(Into::into)),
                session,
                self.runtime.downgrade()
            )
        })
    }

    fn find_async(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        options: Option<&FindOptionsT>,
    ) -> FutureT {
        let coll = self.inner.clone();
        let runtime = self.runtime.downgrade();
        let session = session.map(|s| s.clone());
        let filter = filter.to_owned();
        let options: Option<FindOptions> = options.map(Into::into);

        self.spawn::<CursorT>(async move {
            let filter = Document::try_from(filter)?;

            cursor_session_op!(coll.find(filter).with_options(options), session, runtime)
        })
    }

    fn find_one(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        options: Option<&FindOneOptionsT>,
    ) -> Result<Option<RawDocumentBuf>, ErrorT> {
        self.runtime.block_on(async {
            let filter = Document::try_from(filter)?;

            session_op!(
                self.inner
                    .find_one(filter)
                    .with_options(options.map(Into::into)),
                session
            )
        })
    }

    fn find_one_async(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        options: Option<&FindOneOptionsT>,
    ) -> FutureT {
        let coll = self.inner.clone();
        let session = session.map(|s| s.clone());
        let filter = filter.to_owned();
        let options: Option<FindOneOptions> = options.map(Into::into);

        self.spawn::<Option<RawDocumentBuf>>(async move {
            let filter = Document::try_from(filter)?;

            session_op!(coll.find_one(filter).with_options(options), session)
        })
    }

    fn insert_many(
        &self,
        session: Option<&mut ClientSessionT>,
        docs: Vec<&RawDocument>,
        options: Option<&InsertManyOptionsT>,
    ) -> Result<InsertManyResult, ErrorT> {
        let docs: Vec<RawDocumentBuf> = docs.into_iter().map(ToOwned::to_owned).collect();

        self.runtime.block_on(async {
            session_op!(
                self.inner
                    .insert_many(docs)
                    .with_options(options.map(Into::into)),
                session
            )
        })
    }

    fn insert_many_async(
        &self,
        session: Option<&mut ClientSessionT>,
        docs: Vec<&RawDocument>,
        options: Option<&InsertManyOptionsT>,
    ) -> FutureT {
        let coll = self.inner.clone();
        let session = session.map(|s| s.clone());
        let docs: Vec<RawDocumentBuf> = docs.into_iter().map(ToOwned::to_owned).collect();
        let options: Option<InsertManyOptions> = options.map(Into::into);

        self.spawn::<InsertManyResult>(async move {
            session_op!(coll.insert_many(docs).with_options(options), session)
        })
    }

    fn insert_one(
        &self,
        session: Option<&mut ClientSessionT>,
        doc: &RawDocument,
        options: Option<&InsertOneOptionsT>,
    ) -> Result<InsertOneResult, ErrorT> {
        self.runtime.block_on(async {
            session_op!(
                self.inner
                    .insert_one(doc.to_owned())
                    .with_options(options.map(Into::into)),
                session
            )
        })
    }

    fn insert_one_async(
        &self,
        session: Option<&mut ClientSessionT>,
        doc: &RawDocument,
        options: Option<&InsertOneOptionsT>,
    ) -> FutureT {
        let coll = self.inner.clone();
        let session = session.map(|s| s.clone());
        let doc = doc.to_owned();
        let options: Option<InsertOneOptions> = options.map(Into::into);

        self.spawn::<InsertOneResult>(async move {
            session_op!(coll.insert_one(doc).with_options(options), session)
        })
    }

    fn replace_one(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        replacement: &RawDocument,
        options: Option<&ReplaceOptionsT>,
    ) -> Result<UpdateResult, ErrorT> {
        self.runtime.block_on(async {
            let filter = Document::try_from(filter)?;

            session_op!(
                self.inner
                    .replace_one(filter, replacement.to_owned())
                    .with_options(options.map(Into::into)),
                session
            )
        })
    }

    fn replace_one_async(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        replacement: &RawDocument,
        options: Option<&ReplaceOptionsT>,
    ) -> FutureT {
        let coll = self.inner.clone();
        let session = session.map(|s| s.clone());
        let filter = filter.to_owned();
        let replacement = replacement.to_owned();
        let options: Option<ReplaceOptions> = options.map(Into::into);

        self.spawn::<UpdateResult>(async move {
            let filter = Document::try_from(filter)?;

            session_op!(
                coll.replace_one(filter, replacement).with_options(options),
                session
            )
        })
    }

    fn update_many_document(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        update: &RawDocument,
        options: Option<&UpdateOptionsT>,
    ) -> Result<UpdateResult, ErrorT> {
        self.runtime.block_on(async {
            let filter = Document::try_from(filter)?;
            let update = Document::try_from(update)?;

            session_op!(
                self.inner
                    .update_many(filter, update)
                    .with_options(options.map(Into::into)),
                session
            )
        })
    }

    fn update_many_document_async(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        update: &RawDocument,
        options: Option<&UpdateOptionsT>,
    ) -> FutureT {
        let coll = self.inner.clone();
        let session = session.map(|s| s.clone());
        let filter = filter.to_owned();
        let update = update.to_owned();
        let options: Option<UpdateOptions> = options.map(Into::into);

        self.spawn::<UpdateResult>(async move {
            let filter = Document::try_from(filter)?;
            let update = Document::try_from(update)?;

            session_op!(
                coll.update_many(filter, update).with_options(options),
                session
            )
        })
    }

    fn update_many_pipeline(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        pipeline: Vec<&RawDocument>,
        options: Option<&UpdateOptionsT>,
    ) -> Result<UpdateResult, ErrorT> {
        let update = UpdateModifications::Pipeline(
            pipeline
                .into_iter()
                .map(Document::try_from)
                .collect::<Result<Vec<_>, _>>()?,
        );

        self.runtime.block_on(async {
            let filter = Document::try_from(filter)?;

            session_op!(
                self.inner
                    .update_many(filter, update)
                    .with_options(options.map(Into::into)),
                session
            )
        })
    }

    fn update_many_pipeline_async(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        pipeline: Vec<&RawDocument>,
        options: Option<&UpdateOptionsT>,
    ) -> FutureT {
        let coll = self.inner.clone();
        let session = session.map(|s| s.clone());
        let filter = filter.to_owned();
        let pipeline = pipeline
            .into_iter()
            .map(ToOwned::to_owned)
            .collect::<Vec<_>>();
        let options: Option<UpdateOptions> = options.map(Into::into);

        self.spawn::<UpdateResult>(async move {
            let filter = Document::try_from(filter)?;
            let update = UpdateModifications::Pipeline(
                pipeline
                    .into_iter()
                    .map(Document::try_from)
                    .collect::<Result<Vec<_>, _>>()?,
            );

            session_op!(
                coll.update_many(filter, update).with_options(options),
                session
            )
        })
    }

    fn update_one_document(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        update: &RawDocument,
        options: Option<&UpdateOptionsT>,
    ) -> Result<UpdateResult, ErrorT> {
        self.runtime.block_on(async {
            let filter = Document::try_from(filter)?;
            let update = Document::try_from(update)?;

            session_op!(
                self.inner
                    .update_one(filter, update)
                    .with_options(options.map(Into::into)),
                session
            )
        })
    }

    fn update_one_document_async(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        update: &RawDocument,
        options: Option<&UpdateOptionsT>,
    ) -> FutureT {
        let coll = self.inner.clone();
        let session = session.map(|s| s.clone());
        let filter = filter.to_owned();
        let update = update.to_owned();
        let options: Option<UpdateOptions> = options.map(Into::into);

        self.spawn::<UpdateResult>(async move {
            let filter = Document::try_from(filter)?;
            let update = Document::try_from(update)?;

            session_op!(
                coll.update_one(filter, update).with_options(options),
                session
            )
        })
    }

    fn update_one_pipeline(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        pipeline: Vec<&RawDocument>,
        options: Option<&UpdateOptionsT>,
    ) -> Result<UpdateResult, ErrorT> {
        let update = UpdateModifications::Pipeline(
            pipeline
                .into_iter()
                .map(Document::try_from)
                .collect::<Result<Vec<_>, _>>()?,
        );

        self.runtime.block_on(async {
            let filter = Document::try_from(filter)?;

            session_op!(
                self.inner
                    .update_one(filter, update)
                    .with_options(options.map(Into::into)),
                session
            )
        })
    }

    fn update_one_pipeline_async(
        &self,
        session: Option<&mut ClientSessionT>,
        filter: &RawDocument,
        pipeline: Vec<&RawDocument>,
        options: Option<&UpdateOptionsT>,
    ) -> FutureT {
        let coll = self.inner.clone();
        let session = session.map(|s| s.clone());
        let filter = filter.to_owned();
        let pipeline = pipeline
            .into_iter()
            .map(ToOwned::to_owned)
            .collect::<Vec<_>>();
        let options: Option<UpdateOptions> = options.map(Into::into);

        self.spawn::<UpdateResult>(async move {
            let filter = Document::try_from(filter)?;
            let update = UpdateModifications::Pipeline(
                pipeline
                    .into_iter()
                    .map(Document::try_from)
                    .collect::<Result<Vec<_>, _>>()?,
            );

            session_op!(
                coll.update_one(filter, update).with_options(options),
                session
            )
        })
    }

    // TODO: create_index
    // TODO: create_indexes
    // TODO: create_search_index
    // TODO: create_search_indexes
    // TODO: distinct
    // TODO: drop_index
    // TODO: drop_indexes
    // TODO: drop_search_index
    // TODO: find_one_and_delete
    // TODO: find_one_and_replace
    // TODO: find_one_and_update
    // TODO: insert_one_model
    // TODO: list_index_names
    // TODO: list_indexes
    // TODO: list_search_indexes
    // TODO: namespace
    // TODO: read_concern
    // TODO: replace_one_model
    // TODO: selection_criteria
    // TODO: update_search_index
    // TODO: watch
    // TODO: write_concern
}

impl RuntimeAware for CollectionT {
    fn runtime(&self) -> &RuntimeT {
        &self.runtime
    }
}
