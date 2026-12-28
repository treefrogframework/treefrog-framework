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
use crate::collection::CollectionT;
use crate::collection_options::CollectionOptionsT;
use crate::create_collection_options::CreateCollectionOptionsT;
use crate::cursor::CursorT;
use crate::database_options::DatabaseOptionsT;
use crate::drop_database_options::DropDatabaseOptionsT;
use crate::error::ErrorT;
use crate::future::FutureT;
use crate::private::macros::*;
use crate::run_command_options::RunCommandOptionsT;
use crate::run_cursor_command_options::RunCursorCommandOptionsT;
use crate::runtime::{RuntimeAware, RuntimeT};
use crate::string::StringViewT;

use mongodb::Database;
use mongodb::bson::{Document, RawDocument, RawDocumentBuf};
use mongodb::options::{
    AggregateOptions, CreateCollectionOptions, DropDatabaseOptions, RunCommandOptions,
    RunCursorCommandOptions,
};

#[derive(Clone)]
pub struct DatabaseT {
    inner: Database,
    runtime: RuntimeT,
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_destroy(db: *mut DatabaseT) {
    safe_drop!(db);
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_clone(db: *const DatabaseT) -> *mut DatabaseT {
    safe_into_raw!(safe_as_ref!(db).clone())
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_get_client(db: *const DatabaseT) -> *mut ClientT {
    safe_into_raw!(safe_as_ref!(db).get_client())
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_get_collection(
    db: *const DatabaseT,
    name: StringViewT,
    options: *const CollectionOptionsT,
) -> *mut CollectionT {
    let db = safe_as_ref!(db);
    let name = safe_string_view!(name);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(db.get_collection(name, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_get_name(db: *const DatabaseT) -> StringViewT {
    safe_as_ref!(db).get_name().into()
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_aggregate(
    db: *const DatabaseT,
    session: *mut ClientSessionT,
    pipeline: BsonViewArrayT,
    options: *const AggregateOptionsT,
    error: *mut ErrorT,
) -> *mut CursorT {
    let error = safe_optional_error_as_mut!(error);
    let db = safe_as_ref_with_error!(db, error);
    let session = safe_optional_as_mut!(session);
    let pipeline = safe_bson_view_array_with_error!(pipeline, error);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(safe_result!(
        db.aggregate(session, pipeline, options),
        error
    ))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_aggregate_async(
    db: *const DatabaseT,
    session: *mut ClientSessionT,
    pipeline: BsonViewArrayT,
    options: *const AggregateOptionsT,
) -> *mut FutureT {
    let db = safe_as_ref!(db);
    let session = safe_optional_as_mut!(session);
    let pipeline = safe_bson_view_array!(pipeline);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(db.aggregate_async(session, pipeline, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_create_collection(
    db: *const DatabaseT,
    session: *mut ClientSessionT,
    name: StringViewT,
    options: *const CreateCollectionOptionsT,
    error: *mut ErrorT,
) {
    let error = safe_optional_error_as_mut!(error);
    let db = safe_as_ref_with_error!(db, error);
    let session = safe_optional_as_mut!(session);
    let name = safe_string_view_with_error!(name, error);
    let options = safe_optional_as_ref!(options);

    safe_result!(db.create_collection(session, name, options), error);
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_create_collection_async(
    db: *const DatabaseT,
    session: *mut ClientSessionT,
    name: StringViewT,
    options: *const CreateCollectionOptionsT,
) -> *mut FutureT {
    let db = safe_as_ref!(db);
    let session = safe_optional_as_mut!(session);
    let name = safe_string_view!(name);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(db.create_collection_async(session, name, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_drop(
    db: *const DatabaseT,
    session: *mut ClientSessionT,
    options: *const DropDatabaseOptionsT,
    error: *mut ErrorT,
) {
    let error = safe_optional_error_as_mut!(error);
    let db = safe_as_ref_with_error!(db, error);
    let session = safe_optional_as_mut!(session);
    let options = safe_optional_as_ref!(options);

    safe_result!(db.drop(session, options), error);
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_drop_async(
    db: *const DatabaseT,
    session: *mut ClientSessionT,
    options: *const DropDatabaseOptionsT,
) -> *mut FutureT {
    let db = safe_as_ref!(db);
    let session = safe_optional_as_mut!(session);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(db.drop_async(session, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_run_command(
    db: *const DatabaseT,
    session: *mut ClientSessionT,
    command: BsonViewT,
    options: *const RunCommandOptionsT,
    error: *mut ErrorT,
) -> BsonT {
    let error = safe_optional_error_as_mut!(error);
    let db = safe_as_ref_with_error!(db, error);
    let session = safe_optional_as_mut!(session);
    let command = safe_bson_view_with_error!(command, error);
    let options = safe_optional_as_ref!(options);

    safe_result!(db.run_command(session, command, options), error).into()
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_run_command_async(
    db: *const DatabaseT,
    session: *mut ClientSessionT,
    command: BsonViewT,
    options: *const RunCommandOptionsT,
) -> *mut FutureT {
    let db = safe_as_ref!(db);
    let session = safe_optional_as_mut!(session);
    let command = safe_bson_view!(command);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(db.run_command_async(session, command, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_run_cursor_command(
    db: *const DatabaseT,
    session: *mut ClientSessionT,
    command: BsonViewT,
    options: *const RunCursorCommandOptionsT,
    error: *mut ErrorT,
) -> *mut CursorT {
    let error = safe_optional_error_as_mut!(error);
    let db = safe_as_ref_with_error!(db, error);
    let session = safe_optional_as_mut!(session);
    let command = safe_bson_view_with_error!(command, error);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(safe_result!(
        db.run_cursor_command(session, command, options),
        error
    ))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_run_cursor_command_async(
    db: *const DatabaseT,
    session: *mut ClientSessionT,
    command: BsonViewT,
    options: *const RunCursorCommandOptionsT,
) -> *mut FutureT {
    let db = safe_as_ref!(db);
    let session = safe_optional_as_mut!(session);
    let command = safe_bson_view!(command);
    let options = safe_optional_as_ref!(options);

    safe_into_raw!(db.run_cursor_command_async(session, command, options))
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_get_runtime(db: *const DatabaseT) -> *mut RuntimeT {
    safe_into_raw!(safe_as_ref!(db).get_runtime())
}

#[unsafe(no_mangle)]
pub extern "C" fn mongoac_database_get_runtime_address(db: *const DatabaseT) -> usize {
    safe_as_ref!(db).get_runtime_address()
}

impl DatabaseT {
    #[must_use]
    pub(crate) fn new(
        client: &mongodb::Client,
        runtime: RuntimeT,
        name: &str,
        options: Option<&DatabaseOptionsT>,
    ) -> Self {
        let db = match options {
            Some(options) => client.database_with_options(name, options.into()),
            None => client.database(name),
        };

        DatabaseT { inner: db, runtime }
    }

    #[must_use]
    fn get_client(&self) -> ClientT {
        ClientT::new_from_client(self.inner.client(), &self.runtime)
    }

    #[must_use]
    fn get_collection(&self, name: &str, options: Option<&CollectionOptionsT>) -> CollectionT {
        CollectionT::new(&self.inner, self.runtime.clone(), name, options)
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
        let db = self.inner.clone();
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
                db.aggregate(pipeline)
                    .with_type::<RawDocumentBuf>()
                    .with_options(options),
                session,
                runtime
            )
        })
    }

    fn create_collection(
        &self,
        session: Option<&mut ClientSessionT>,
        name: &str,
        options: Option<&CreateCollectionOptionsT>,
    ) -> Result<(), ErrorT> {
        self.runtime.block_on(async {
            session_op!(
                self.inner
                    .create_collection(name)
                    .with_options(options.map(Into::into)),
                session
            )
        })
    }

    fn create_collection_async(
        &self,
        session: Option<&mut ClientSessionT>,
        name: &str,
        options: Option<&CreateCollectionOptionsT>,
    ) -> FutureT {
        let db = self.inner.clone();
        let session = session.map(|s| s.clone());
        let name = name.to_owned();
        let options: Option<CreateCollectionOptions> = options.map(Into::into);

        self.spawn::<()>(async move {
            session_op!(db.create_collection(name).with_options(options), session)
        })
    }

    fn drop(
        &self,
        session: Option<&mut ClientSessionT>,
        options: Option<&DropDatabaseOptionsT>,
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
        options: Option<&DropDatabaseOptionsT>,
    ) -> FutureT {
        let db = self.inner.clone();
        let session = session.map(|s| s.clone());
        let options: Option<DropDatabaseOptions> = options.map(Into::into);

        self.spawn::<()>(async move { session_op!(db.drop().with_options(options), session) })
    }

    fn run_command(
        &self,
        session: Option<&mut ClientSessionT>,
        command: &RawDocument,
        options: Option<&RunCommandOptionsT>,
    ) -> Result<RawDocumentBuf, ErrorT> {
        self.runtime.block_on(async {
            let doc = session_op!(
                self.inner
                    .run_raw_command(command.to_owned())
                    .with_options(options.map(Into::into)),
                session
            )?;

            RawDocumentBuf::try_from(doc).map_err(Into::into)
        })
    }

    fn run_command_async(
        &self,
        session: Option<&mut ClientSessionT>,
        command: &RawDocument,
        options: Option<&RunCommandOptionsT>,
    ) -> FutureT {
        let db = self.inner.clone();
        let session = session.map(|s| s.clone());
        let command = command.to_owned();
        let options: Option<RunCommandOptions> = options.map(Into::into);

        self.spawn::<RawDocumentBuf>(async move {
            let doc = session_op!(db.run_raw_command(command).with_options(options), session)?;

            RawDocumentBuf::try_from(doc).map_err(Into::into)
        })
    }

    fn run_cursor_command(
        &self,
        session: Option<&mut ClientSessionT>,
        command: &RawDocument,
        options: Option<&RunCursorCommandOptionsT>,
    ) -> Result<CursorT, ErrorT> {
        self.runtime.block_on(async {
            cursor_session_op!(
                self.inner
                    .run_raw_cursor_command(command.to_owned())
                    .with_options(options.map(Into::into)),
                session,
                self.runtime.downgrade()
            )
        })
    }

    fn run_cursor_command_async(
        &self,
        session: Option<&mut ClientSessionT>,
        command: &RawDocument,
        options: Option<&RunCursorCommandOptionsT>,
    ) -> FutureT {
        let db = self.inner.clone();
        let runtime = self.runtime.downgrade();
        let session = session.map(|s| s.clone());
        let command = command.to_owned();
        let options: Option<RunCursorCommandOptions> = options.map(Into::into);

        self.spawn::<CursorT>(async move {
            cursor_session_op!(
                db.run_raw_cursor_command(command).with_options(options),
                session,
                runtime
            )
        })
    }

    // TODO: gridfs_bucket
    // TODO: list_collection_names
    // TODO: list_collections
    // TODO: read_concern
    // TODO: selection_criteria
    // TODO: watch
    // TODO: write_concern
}

impl RuntimeAware for DatabaseT {
    fn runtime(&self) -> &RuntimeT {
        &self.runtime
    }
}
