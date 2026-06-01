#include "execute/query_registry.h"

#include <boost/unordered/unordered_flat_map.hpp>
#include <functional>
#include <string_view>
#include <utility>
#include <vector>

#include "execute/query_builder.h"
#include "reader/isq_reader.h"
#include "util/assert.h"

namespace {

using query::Add;
using query::And;
using query::Avg;
using query::BuildPlan;
using query::CaseWhen;
using query::Col;
using query::Count;
using query::CountDistinct;
using query::CountDistinctString;
using query::DateForm;
using query::Eq;
using query::Extract;
using query::Ge;
using query::Gt;
using query::Le;
using query::Length;
using query::Like;
using query::Max;
using query::Min;
using query::MinString;
using query::Ne;
using query::NotLike;
using query::Or;
using query::QuerySpec;
using query::RegexpReplace;
using query::Str;
using query::Sub;
using query::Sum;
using query::Val;

using Scheme = std::vector<ColScheme>;

ui64 ColumnId(const Scheme& scheme, std::string_view name) {
    for (ui64 id = 0; id < scheme.size(); ++id) {
        if (scheme[id].name == name) {
            return id;
        }
    }
    SEND_MESSAGE("Unknown column: " + std::string(name));
}

using QueryFactory = std::function<QuerySpec(const Scheme&)>;

QuerySpec Rows(std::vector<ui64> scan_cols, ExprPtr filter = nullptr) {
    QuerySpec spec;
    spec.scan_cols = std::move(scan_cols);
    spec.filter = std::move(filter);
    return spec;
}

QuerySpec AllRows(ExprPtr filter = nullptr) {
    QuerySpec spec;
    spec.scan_all = true;
    spec.filter = std::move(filter);
    return spec;
}

QuerySpec Global(std::vector<ui64> scan_cols, std::vector<AggrPtr> aggrs,
                 std::vector<ExprPtr> aggr_exprs, ExprPtr filter = nullptr) {
    QuerySpec spec;
    spec.scan_cols = std::move(scan_cols);
    spec.filter = std::move(filter);
    spec.result_kind = QuerySpec::ResultKind::kGlobalAggr;
    spec.aggrs = std::move(aggrs);
    spec.aggr_exprs = std::move(aggr_exprs);
    return spec;
}

QuerySpec Group(std::vector<ui64> scan_cols, std::vector<ExprPtr> keys,
                std::vector<AggrPtr> aggrs, std::vector<ExprPtr> aggr_exprs,
                ExprPtr filter = nullptr) {
    QuerySpec spec;
    spec.scan_cols = std::move(scan_cols);
    spec.filter = std::move(filter);
    spec.result_kind = QuerySpec::ResultKind::kGroupBy;
    spec.group_exprs = std::move(keys);
    spec.aggrs = std::move(aggrs);
    spec.aggr_exprs = std::move(aggr_exprs);
    return spec;
}

ExprPtr NonEmpty(ui64 col) { return Ne(Col(col), Str("")); }

ExprPtr Counter62InJuly(ui64 counter_col, ui64 date_col) {
    return And(And(Eq(Col(counter_col), Val<i32>(62)),
                   Ge(Col(date_col), Val<IsqDate>({2013, 7, 1}))),
               Le(Col(date_col), Val<IsqDate>({2013, 7, 31})));
}

void Order(QuerySpec& spec, ui64 col, bool asc) {
    spec.order_by = {{col, asc}};
}

void OrderLimit(QuerySpec& spec, ui64 col, bool asc, ui64 limit,
                ui64 offset = 0) {
    spec.order_by = {{col, asc}};
    spec.order_limit = limit;
    spec.order_offset = offset;
}

const boost::unordered_flat_map<int, QueryFactory>& Registry() {
    static const boost::unordered_flat_map<int, QueryFactory> registry = {
        {0,
         [](const Scheme& scheme) {
             return Global({ColumnId(scheme, "WatchID")}, {Count()}, {Col(0)});
         }},
        {1,
         [](const Scheme& scheme) {
             return Global({ColumnId(scheme, "AdvEngineID")}, {Count()},
                           {Col(0)}, Ne(Col(0), Val<i16>(0)));
         }},
        {2,
         [](const Scheme& scheme) {
             return Global({ColumnId(scheme, "AdvEngineID"),
                            ColumnId(scheme, "ResolutionWidth")},
                           {Sum<i16>(), Count(), Avg<i16>()},
                           {Col(0), Col(0), Col(1)});
         }},
        {3,
         [](const Scheme& scheme) {
             return Global({ColumnId(scheme, "UserID")}, {Avg<i64>()},
                           {Col(0)});
         }},
        {4,
         [](const Scheme& scheme) {
             return Global({ColumnId(scheme, "UserID")}, {CountDistinct<i64>()},
                           {Col(0)});
         }},
        {5,
         [](const Scheme& scheme) {
             return Global({ColumnId(scheme, "SearchPhrase")},
                           {CountDistinctString()}, {Col(0)});
         }},
        {6,
         [](const Scheme& scheme) {
             return Global({ColumnId(scheme, "EventDate")},
                           {Min<IsqDate>(), Max<IsqDate>()}, {Col(0), Col(0)});
         }},
        {7,
         [](const Scheme& scheme) {
             QuerySpec spec =
                 Group({ColumnId(scheme, "AdvEngineID")}, {Col(0)}, {Count()},
                       {Col(0)}, Ne(Col(0), Val<i16>(0)));
             Order(spec, 1, false);
             return spec;
         }},
        {8,
         [](const Scheme& scheme) {
             QuerySpec spec = Group(
                 {ColumnId(scheme, "RegionID"), ColumnId(scheme, "UserID")},
                 {Col(0)}, {CountDistinct<i64>()}, {Col(1)});
             OrderLimit(spec, 1, false, 10);
             return spec;
         }},
        {9,
         [](const Scheme& scheme) {
             QuerySpec spec = Group(
                 {ColumnId(scheme, "RegionID"), ColumnId(scheme, "AdvEngineID"),
                  ColumnId(scheme, "ResolutionWidth"),
                  ColumnId(scheme, "UserID")},
                 {Col(0)},
                 {Sum<i16>(), Count(), Avg<i16>(), CountDistinct<i64>()},
                 {Col(1), Col(0), Col(2), Col(3)});
             OrderLimit(spec, 2, false, 10);
             return spec;
         }},
        {10,
         [](const Scheme& scheme) {
             QuerySpec spec =
                 Group({ColumnId(scheme, "MobilePhoneModel"),
                        ColumnId(scheme, "UserID")},
                       {Col(0)}, {CountDistinct<i64>()}, {Col(1)}, NonEmpty(0));
             OrderLimit(spec, 1, false, 10);
             return spec;
         }},
        {11,
         [](const Scheme& scheme) {
             QuerySpec spec = Group({ColumnId(scheme, "MobilePhone"),
                                     ColumnId(scheme, "MobilePhoneModel"),
                                     ColumnId(scheme, "UserID")},
                                    {Col(0), Col(1)}, {CountDistinct<i64>()},
                                    {Col(2)}, NonEmpty(1));
             OrderLimit(spec, 2, false, 10);
             return spec;
         }},
        {12,
         [](const Scheme& scheme) {
             QuerySpec spec = Group({ColumnId(scheme, "SearchPhrase")},
                                    {Col(0)}, {Count()}, {Col(0)}, NonEmpty(0));
             OrderLimit(spec, 1, false, 10);
             return spec;
         }},
        {13,
         [](const Scheme& scheme) {
             QuerySpec spec = Group(
                 {ColumnId(scheme, "SearchPhrase"), ColumnId(scheme, "UserID")},
                 {Col(0)}, {CountDistinct<i64>()}, {Col(1)}, NonEmpty(0));
             OrderLimit(spec, 1, false, 10);
             return spec;
         }},
        {14,
         [](const Scheme& scheme) {
             QuerySpec spec =
                 Group({ColumnId(scheme, "SearchEngineID"),
                        ColumnId(scheme, "SearchPhrase")},
                       {Col(0), Col(1)}, {Count()}, {Col(0)}, NonEmpty(1));
             OrderLimit(spec, 2, false, 10);
             return spec;
         }},
        {15,
         [](const Scheme& scheme) {
             QuerySpec spec = Group({ColumnId(scheme, "UserID")}, {Col(0)},
                                    {Count()}, {Col(0)});
             OrderLimit(spec, 1, false, 10);
             return spec;
         }},
        {16,
         [](const Scheme& scheme) {
             QuerySpec spec = Group(
                 {ColumnId(scheme, "UserID"), ColumnId(scheme, "SearchPhrase")},
                 {Col(0), Col(1)}, {Count()}, {Col(0)});
             OrderLimit(spec, 2, false, 10);
             return spec;
         }},
        {17,
         [](const Scheme& scheme) {
             QuerySpec spec = Group(
                 {ColumnId(scheme, "UserID"), ColumnId(scheme, "SearchPhrase")},
                 {Col(0), Col(1)}, {Count()}, {Col(0)});
             spec.group_limit = 10;
             return spec;
         }},
        {18,
         [](const Scheme& scheme) {
             QuerySpec spec = Group(
                 {ColumnId(scheme, "UserID"), ColumnId(scheme, "EventTime"),
                  ColumnId(scheme, "SearchPhrase")},
                 {Col(0), Extract(Col(1), 4), Col(2)}, {Count()}, {Col(0)});
             OrderLimit(spec, 3, false, 10);
             return spec;
         }},
        {19,
         [](const Scheme& scheme) {
             return Rows({ColumnId(scheme, "UserID")},
                         Eq(Col(0), Val<i64>(435090932899640449LL)));
         }},
        {20,
         [](const Scheme& scheme) {
             return Global({ColumnId(scheme, "URL")}, {Count()}, {Col(0)},
                           Like(Col(0), "%google%"));
         }},
        {21,
         [](const Scheme& scheme) {
             QuerySpec spec = Group(
                 {ColumnId(scheme, "URL"), ColumnId(scheme, "SearchPhrase")},
                 {Col(1)}, {MinString(), Count()}, {Col(0), Col(1)},
                 And(Like(Col(0), "%google%"), NonEmpty(1)));
             OrderLimit(spec, 2, false, 10);
             return spec;
         }},
        {22,
         [](const Scheme& scheme) {
             QuerySpec spec = Group(
                 {ColumnId(scheme, "Title"), ColumnId(scheme, "URL"),
                  ColumnId(scheme, "SearchPhrase"), ColumnId(scheme, "UserID")},
                 {Col(2)},
                 {MinString(), MinString(), Count(), CountDistinct<i64>()},
                 {Col(1), Col(0), Col(2), Col(3)},
                 And(And(Like(Col(0), "%Google%"),
                         NotLike(Col(1), "%.google.%")),
                     NonEmpty(2)));
             OrderLimit(spec, 3, false, 10);
             return spec;
         }},
        {23,
         [](const Scheme& scheme) {
             QuerySpec spec =
                 AllRows(Like(Col(ColumnId(scheme, "URL")), "%google%"));
             OrderLimit(spec, ColumnId(scheme, "EventTime"), true, 10);
             return spec;
         }},
        {24,
         [](const Scheme& scheme) {
             QuerySpec spec = Rows({ColumnId(scheme, "SearchPhrase"),
                                    ColumnId(scheme, "EventTime")},
                                   NonEmpty(0));
             OrderLimit(spec, 1, true, 10);
             spec.projection = {0};
             return spec;
         }},
        {25,
         [](const Scheme& scheme) {
             QuerySpec spec =
                 Rows({ColumnId(scheme, "SearchPhrase")}, NonEmpty(0));
             OrderLimit(spec, 0, true, 10);
             return spec;
         }},
        {26,
         [](const Scheme& scheme) {
             QuerySpec spec = Rows({ColumnId(scheme, "SearchPhrase"),
                                    ColumnId(scheme, "EventTime")},
                                   NonEmpty(0));
             spec.order_by = {{1, true}, {0, true}};
             spec.order_limit = 10;
             spec.projection = {0};
             return spec;
         }},
        {27,
         [](const Scheme& scheme) {
             QuerySpec spec =
                 Group({ColumnId(scheme, "CounterID"), ColumnId(scheme, "URL")},
                       {Col(0)}, {Avg<i64>(), Count()},
                       {Length(Col(1)), Col(0)}, NonEmpty(1));
             spec.post_filter = Gt(Col(2), Val<i64>(100000LL));
             OrderLimit(spec, 1, false, 25);
             return spec;
         }},
        {28,
         [](const Scheme& scheme) {
             ExprPtr host = RegexpReplace(
                 Col(0), "^https?://(?:www\\.)?([^/]+)/.*$", "\\1");
             QuerySpec spec =
                 Group({ColumnId(scheme, "Referer")}, {host},
                       {Avg<i64>(), Count(), MinString()},
                       {Length(Col(0)), Col(0), Col(0)}, NonEmpty(0));
             spec.post_filter = Gt(Col(2), Val<i64>(100000LL));
             OrderLimit(spec, 1, false, 25);
             return spec;
         }},
        {29,
         [](const Scheme& scheme) {
             std::vector<AggrPtr> aggrs;
             std::vector<ExprPtr> exprs;
             aggrs.reserve(90);
             exprs.reserve(90);
             for (i16 k = 0; k < 90; ++k) {
                 aggrs.push_back(Sum<i64>());
                 exprs.push_back(Add(Col(0), Val<i16>(k)));
             }
             return Global({ColumnId(scheme, "ResolutionWidth")},
                           std::move(aggrs), std::move(exprs));
         }},
        {30,
         [](const Scheme& scheme) {
             QuerySpec spec = Group(
                 {ColumnId(scheme, "SearchEngineID"),
                  ColumnId(scheme, "ClientIP"), ColumnId(scheme, "IsRefresh"),
                  ColumnId(scheme, "ResolutionWidth"),
                  ColumnId(scheme, "SearchPhrase")},
                 {Col(0), Col(1)}, {Count(), Sum<i16>(), Avg<i16>()},
                 {Col(0), Col(2), Col(3)}, NonEmpty(4));
             OrderLimit(spec, 2, false, 10);
             return spec;
         }},
        {31,
         [](const Scheme& scheme) {
             QuerySpec spec = Group(
                 {ColumnId(scheme, "WatchID"), ColumnId(scheme, "ClientIP"),
                  ColumnId(scheme, "IsRefresh"),
                  ColumnId(scheme, "ResolutionWidth"),
                  ColumnId(scheme, "SearchPhrase")},
                 {Col(0), Col(1)}, {Count(), Sum<i16>(), Avg<i16>()},
                 {Col(0), Col(2), Col(3)}, NonEmpty(4));
             OrderLimit(spec, 2, false, 10);
             return spec;
         }},
        {32,
         [](const Scheme& scheme) {
             QuerySpec spec = Group(
                 {ColumnId(scheme, "WatchID"), ColumnId(scheme, "ClientIP"),
                  ColumnId(scheme, "IsRefresh"),
                  ColumnId(scheme, "ResolutionWidth")},
                 {Col(0), Col(1)}, {Count(), Sum<i16>(), Avg<i16>()},
                 {Col(0), Col(2), Col(3)});
             OrderLimit(spec, 2, false, 10);
             return spec;
         }},
        {33,
         [](const Scheme& scheme) {
             QuerySpec spec = Group({ColumnId(scheme, "URL")}, {Col(0)},
                                    {Count()}, {Col(0)});
             OrderLimit(spec, 1, false, 10);
             return spec;
         }},
        {34,
         [](const Scheme& scheme) {
             QuerySpec spec = Group({ColumnId(scheme, "URL")},
                                    {Val<i32>(1), Col(0)}, {Count()}, {Col(0)});
             OrderLimit(spec, 2, false, 10);
             return spec;
         }},
        {35,
         [](const Scheme& scheme) {
             QuerySpec spec =
                 Group({ColumnId(scheme, "ClientIP")},
                       {Col(0), Sub(Col(0), Val<i32>(1)),
                        Sub(Col(0), Val<i32>(2)), Sub(Col(0), Val<i32>(3))},
                       {Count()}, {Col(0)});
             OrderLimit(spec, 4, false, 10);
             return spec;
         }},
        {36,
         [](const Scheme& scheme) {
             QuerySpec spec = Group(
                 {ColumnId(scheme, "CounterID"), ColumnId(scheme, "EventDate"),
                  ColumnId(scheme, "DontCountHits"),
                  ColumnId(scheme, "IsRefresh"), ColumnId(scheme, "URL")},
                 {Col(4)}, {Count()}, {Col(0)},
                 And(And(Counter62InJuly(0, 1),
                         And(Eq(Col(2), Val<i16>(0)), Eq(Col(3), Val<i16>(0)))),
                     NonEmpty(4)));
             OrderLimit(spec, 1, false, 10);
             return spec;
         }},
        {37,
         [](const Scheme& scheme) {
             QuerySpec spec = Group(
                 {ColumnId(scheme, "CounterID"), ColumnId(scheme, "EventDate"),
                  ColumnId(scheme, "DontCountHits"),
                  ColumnId(scheme, "IsRefresh"), ColumnId(scheme, "Title")},
                 {Col(4)}, {Count()}, {Col(0)},
                 And(And(Counter62InJuly(0, 1),
                         And(Eq(Col(2), Val<i16>(0)), Eq(Col(3), Val<i16>(0)))),
                     NonEmpty(4)));
             OrderLimit(spec, 1, false, 10);
             return spec;
         }},
        {38,
         [](const Scheme& scheme) {
             QuerySpec spec = Group(
                 {ColumnId(scheme, "CounterID"), ColumnId(scheme, "EventDate"),
                  ColumnId(scheme, "IsRefresh"), ColumnId(scheme, "IsLink"),
                  ColumnId(scheme, "IsDownload"), ColumnId(scheme, "URL")},
                 {Col(5)}, {Count()}, {Col(0)},
                 And(Counter62InJuly(0, 1), And(Eq(Col(2), Val<i16>(0)),
                                                And(Ne(Col(3), Val<i16>(0)),
                                                    Eq(Col(4), Val<i16>(0))))));
             OrderLimit(spec, 1, false, 10, 1000);
             return spec;
         }},
        {39,
         [](const Scheme& scheme) {
             ExprPtr src = CaseWhen(
                 {{And(Eq(Col(4), Val<i16>(0)), Eq(Col(5), Val<i16>(0))),
                   Col(6)}});
             QuerySpec spec = Group(
                 {ColumnId(scheme, "CounterID"), ColumnId(scheme, "EventDate"),
                  ColumnId(scheme, "IsRefresh"),
                  ColumnId(scheme, "TraficSourceID"),
                  ColumnId(scheme, "SearchEngineID"),
                  ColumnId(scheme, "AdvEngineID"), ColumnId(scheme, "Referer"),
                  ColumnId(scheme, "URL")},
                 {Col(3), Col(4), Col(5), src, Col(7)}, {Count()}, {Col(0)},
                 And(Counter62InJuly(0, 1), Eq(Col(2), Val<i16>(0))));
             OrderLimit(spec, 5, false, 10, 1000);
             return spec;
         }},
        {40,
         [](const Scheme& scheme) {
             ExprPtr src_in =
                 Or(Eq(Col(3), Val<i16>(-1)), Eq(Col(3), Val<i16>(6)));
             QuerySpec spec = Group(
                 {ColumnId(scheme, "CounterID"), ColumnId(scheme, "EventDate"),
                  ColumnId(scheme, "IsRefresh"),
                  ColumnId(scheme, "TraficSourceID"),
                  ColumnId(scheme, "RefererHash"), ColumnId(scheme, "URLHash")},
                 {Col(5), Col(1)}, {Count()}, {Col(0)},
                 And(And(Counter62InJuly(0, 1),
                         And(Eq(Col(2), Val<i16>(0)), src_in)),
                     Eq(Col(4), Val<i64>(3594120000172545465LL))));
             OrderLimit(spec, 2, false, 10, 100);
             return spec;
         }},
        {41,
         [](const Scheme& scheme) {
             QuerySpec spec = Group(
                 {ColumnId(scheme, "CounterID"), ColumnId(scheme, "EventDate"),
                  ColumnId(scheme, "IsRefresh"),
                  ColumnId(scheme, "DontCountHits"),
                  ColumnId(scheme, "URLHash"),
                  ColumnId(scheme, "WindowClientWidth"),
                  ColumnId(scheme, "WindowClientHeight")},
                 {Col(5), Col(6)}, {Count()}, {Col(0)},
                 And(And(Counter62InJuly(0, 1),
                         And(Eq(Col(2), Val<i16>(0)), Eq(Col(3), Val<i16>(0)))),
                     Eq(Col(4), Val<i64>(2868770270353813622LL))));
             OrderLimit(spec, 2, false, 10, 10000);
             return spec;
         }},
        {42,
         [](const Scheme& scheme) {
             ExprPtr hour = DateForm(Col(4), "%Y-%m-%d %H:00:00");
             QuerySpec spec = Group(
                 {ColumnId(scheme, "CounterID"), ColumnId(scheme, "EventDate"),
                  ColumnId(scheme, "IsRefresh"),
                  ColumnId(scheme, "DontCountHits"),
                  ColumnId(scheme, "EventTime")},
                 {hour}, {Count()}, {Col(0)},
                 And(And(And(Eq(Col(0), Val<i32>(62)),
                             Ge(Col(1), Val<IsqDate>({2013, 7, 14}))),
                         Le(Col(1), Val<IsqDate>({2013, 7, 15}))),
                     And(Eq(Col(2), Val<i16>(0)), Eq(Col(3), Val<i16>(0)))));
             OrderLimit(spec, 0, true, 10, 1000);
             return spec;
         }},
    };
    return registry;
}

}

OpPtr BuildQueryPlan(int query_num, const std::string& isq_path) {
    auto it = Registry().find(query_num);
    if (it == Registry().end()) {
        return nullptr;
    }
    IsqReader reader(isq_path);
    const Scheme& scheme = reader.GetScheme();
    QuerySpec spec = it->second(scheme);
    return BuildPlan(std::move(reader), std::move(spec));
}
