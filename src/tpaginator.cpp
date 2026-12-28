/* Copyright (c) 2011-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 *
 * Author: Darko Goleš
 * Author: Carlos Mafla <gigo6000@hotmail.com>
 * Author: Vo Xuan Tien <tien.xuan.vo@gmail.com>
 * Modified by AOYAMA Kazuharu
 */

#include <QtCore>
#include <TPaginator>
#include <cmath>

/*!
  \class TPaginator
  \brief The TPaginator class calculates the page numbers for pagination.

  \code
  // Controller
  TSqlORMapper<BlogObject> mapper;
  TPaginator pager(mapper.findCount(), 20);          // 20 items per page
  pager.setCurrentPage(request().queryItemValue("page", "1").toInt());
  auto blogList = tfGetModelListByCriteria<Blog, BlogObject>(TCriteria(), BlogObject::Id, Tf::DescendingOrder, pager.itemCountPerPage(), pager.offset());
  texport(pager);
  texport(blogList);
  render();

  // View
  <% tfetch(TPaginator, pager); %>
  <% for (int page : pager.range()) { %>
    <%== linkTo(QString::number(page), urlq(QString("page=%1").arg(page))) %>
  <% } %>
  \endcode
*/

/*!
  Constructs a paginator. \a itemsTotal is the total number of items,
  \a itemsPerPage is the maximum number of items per page, and \a midRange is the
  number of page numbers returned by range(). If \a midRange is an even number, it
  is incremented by one.
*/
TPaginator::TPaginator(int itemsTotal, int itemsPerPage, int midRange) :
    _itemsTotal(itemsTotal),
    _itemsPerPage(itemsPerPage),
    _midRange(midRange)
{
    calculateNumPages();
}

/*!
  Copy constructor.
*/
TPaginator::TPaginator(const TPaginator &other) :
    _itemsTotal(other._itemsTotal),
    _itemsPerPage(other._itemsPerPage),
    _midRange(other._midRange),
    _numPages(other._numPages),
    _currentPage(other._currentPage)
{
}

/*!
  Assignment operator
*/
TPaginator &TPaginator::operator=(const TPaginator &other)
{
    _itemsTotal = other._itemsTotal;
    _itemsPerPage = other._itemsPerPage;
    _midRange = other._midRange;
    _numPages = other._numPages;
    _currentPage = other._currentPage;
    return *this;
}

/*!
  Calculates the total number of pages.
  Internal use only.
*/
void TPaginator::calculateNumPages()
{
    _itemsTotal = qMax(_itemsTotal, 0);
    _itemsPerPage = qMax(_itemsPerPage, 1);

    // midRange must be odd number
    _midRange = qMax(_midRange, 1);
    _midRange = (_midRange % 2) ? _midRange : _midRange + 1;

    // total number of pages
    _numPages = qMax((int)ceil(_itemsTotal / (double)_itemsPerPage), 1);
}

/*!
  Returns the number of the items before the first one of the current page. It can be
  used for TSqlORMapper::setOffset().
*/
int TPaginator::offset() const
{
    return (currentPage() - 1) * _itemsPerPage;
}

/*!
  Sets the total number of items to \a total.
*/
void TPaginator::setItemTotalCount(int total)
{
    _itemsTotal = total;
    calculateNumPages();
}

/*!
  Sets the maximum number of items per page to \a count.
*/
void TPaginator::setItemCountPerPage(int count)
{
    _itemsPerPage = count;
    calculateNumPages();
}

/*!
  Sets the number of page numbers returned by range() to \a range. If it is an even
  number, it is incremented by one.
*/
void TPaginator::setMidRange(int range)
{
    _midRange = range;
    calculateNumPages();
}

/*!
  Sets the current page to \a page, which starts at 1. If the page doesn't exist,
  the first page is regarded as the current one.
*/
void TPaginator::setCurrentPage(int page)
{
    _currentPage = page;
}

/*!
  Returns the list of the page numbers around the current page, to be shown on a
  pagination bar. The maximum number of them is midRange().
*/
QList<int> TPaginator::range() const
{
    QList<int> ret;

    int start = qMax(currentPage() - _midRange / 2, 1);
    int end;

    if (start == 1) {
        end = std::min(_midRange, _numPages);
    } else {
        end = std::min(currentPage() + _midRange / 2, _numPages);

        if (end == _numPages) {
            start = qMax(end - _midRange + 1, 1);
        }
    }

    for (int i = start; i <= end; ++i) {
        ret << i;
    }
    return ret;
}

/*!
  Returns the number of the items on the current page.
*/
int TPaginator::itemCountOfCurrentPage() const
{
    return qBound(0, _itemsTotal - offset(), _itemsPerPage);
}

/*!
  Returns the current page number, which starts at 1.
*/
int TPaginator::currentPage() const
{
    return hasPage(_currentPage) ? _currentPage : 1;
}

/*!
  \fn int TPaginator::itemTotalCount() const
  Returns the total number of items.
*/

/*!
  \fn int TPaginator::numPages() const
  Returns the total number of pages, which is 1 or more.
*/

/*!
  \fn int TPaginator::itemCountPerPage() const
  Returns the maximum number of items to be shown per page.
*/

/*!
  \fn int TPaginator::midRange() const
  Returns the maximum number of page numbers returned by range().
*/

/*!
  \fn int TPaginator::firstPage() const
  Returns the first page number, always 1.
*/

/*!
  \fn int TPaginator::previousPage() const
  Returns the page number before the current page, or 1 if the current page is the
  first one.
*/

/*!
  \fn int TPaginator::nextPage() const
  Returns the page number after the current page, or the last page number if the
  current page is the last one.
*/

/*!
  \fn int TPaginator::lastPage() const
  Returns the last page number.
*/

/*!
  \fn bool TPaginator::hasPrevious() const
  Returns true if there is at least one page before the current page;
  otherwise returns false.
*/

/*!
  \fn bool TPaginator::hasNext() const
  Returns true if there is at least one page after the current page;
  otherwise returns false.
*/

/*!
  \fn bool TPaginator::hasPage(int page) const
  Returns true if \a page is a valid page; otherwise returns false.
*/
