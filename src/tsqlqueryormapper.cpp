/* Copyright (c) 2011-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <TSqlQueryORMapper>

/*!
  \class TSqlQueryORMapper
  \brief The TSqlQueryORMapper class is a template class that retrieves objects of
  TSqlObject by executing SQL statements.

  The template parameter is a subclass of TSqlObject. The columns of the result
  are set to the properties with the same name.

  \code
  TSqlQueryORMapper<BlogObject> mapper;
  mapper.prepare("SELECT * FROM blog WHERE title LIKE ? ORDER BY id").addBind("Qt%");
  if (mapper.exec()) {
      while (mapper.next()) {
          BlogObject obj = mapper.value();
      }
  }
  \endcode

  If the database reports the number of the rows, i.e. size() isn't -1, a
  range-based for loop can also be used. For SQLite, use next().
  \sa TSqlQuery, TSqlObject, TSqlORMapper
*/
