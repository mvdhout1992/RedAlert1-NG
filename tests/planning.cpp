#include "../redalert/planroute.h"
#include <stdio.h>
#include <vector>

static int Errors = 0;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "Line %d: %s is false\n", __LINE__, #condition);                                           \
            Errors++;                                                                                                  \
        }                                                                                                              \
    } while (0)

static int Object_Target(int id)
{
    return (28 << 24) | (id & 0xFFFFFF);
}

static int Cell_Target(int cell)
{
    return Plan_Cell_Target(cell);
}

static PlanOrder Order(int mission, int target, int destination)
{
    PlanOrder order;
    order.Mission = mission;
    order.Target = target;
    order.Destination = destination;
    return order;
}

static PlanOrder Move_To(int cell)
{
    return Order(PLAN_MISSION_MOVE, 0, Cell_Target(cell));
}

static void Test_Orders()
{
    CHECK(!Plan_Mission_Allowed(0));
    CHECK(Plan_Mission_Allowed(PLAN_MISSION_MOVE));
    CHECK(Plan_Mission_Allowed(PLAN_MISSION_ATTACK));
    CHECK(Plan_Mission_Allowed(PLAN_MISSION_GUARD_AREA));
    CHECK(Plan_Mission_Allowed(PLAN_MISSION_ENTER));
    CHECK(Plan_Mission_Allowed(PLAN_MISSION_CAPTURE));
    CHECK(Plan_Mission_Allowed(PLAN_MISSION_SABOTAGE));
    CHECK(Plan_Mission_Allowed(PLAN_MISSION_HARVEST));
    CHECK(!Plan_Mission_Allowed(PLAN_MISSION_QMOVE));
    CHECK(Plan_Normalize_Mission(PLAN_MISSION_QMOVE) == PLAN_MISSION_MOVE);
    CHECK(Plan_Normalize_Mission(PLAN_MISSION_ATTACK) == PLAN_MISSION_ATTACK);

    /*
    ** The key is the target if there is one, otherwise the destination.
    */
    PlanOrder move = Move_To(5);
    CHECK(Plan_Order_Key(move) == Cell_Target(5));
    CHECK(!Plan_Order_Is_Terminal(move));

    PlanOrder guard = Order(PLAN_MISSION_GUARD_AREA, Cell_Target(7), 0);
    CHECK(Plan_Order_Key(guard) == Cell_Target(7));
    CHECK(Plan_Order_Is_Terminal(guard));

    PlanOrder attackObject = Order(PLAN_MISSION_ATTACK, Object_Target(3), 0);
    CHECK(Plan_Order_Key(attackObject) == Object_Target(3));
    CHECK(!Plan_Order_Is_Terminal(attackObject));

    PlanOrder attackCell = Order(PLAN_MISSION_ATTACK, Cell_Target(4), 0);
    CHECK(Plan_Order_Key(attackCell) == Cell_Target(4));
    CHECK(Plan_Order_Is_Terminal(attackCell));

    PlanOrder enter = Order(PLAN_MISSION_ENTER, 0, Object_Target(8));
    CHECK(Plan_Order_Key(enter) == Object_Target(8));
    CHECK(Plan_Order_Is_Terminal(enter));

    PlanOrder capture = Order(PLAN_MISSION_CAPTURE, 0, Object_Target(8));
    CHECK(Plan_Order_Is_Terminal(capture));

    PlanOrder sabotage = Order(PLAN_MISSION_SABOTAGE, 0, Object_Target(8));
    CHECK(Plan_Order_Is_Terminal(sabotage));

    PlanOrder harvest = Order(PLAN_MISSION_HARVEST, 0, Cell_Target(9));
    CHECK(Plan_Order_Key(harvest) == Cell_Target(9));
    CHECK(Plan_Order_Is_Terminal(harvest));
}

static void Test_Add()
{
    std::vector<PlanRoute> routes;
    CHECK(Plan_Route_Count(routes, 1) == 0);
    CHECK(Plan_Find_Route(routes, 10) == NULL);

    /*
    ** The first order makes a route, which starts uncommitted and not running.
    */
    CHECK(Plan_Add_Order(routes, 10, 1, Move_To(1), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(routes.size() == 1);
    PlanRoute const* route = Plan_Find_Route(routes, 10);
    CHECK(route != NULL);
    CHECK(route->Unit == 10);
    CHECK(route->House == 1);
    CHECK(route->OrderCount == 1);
    CHECK(route->Committed == 0);
    CHECK(route->LoopStart == -1);
    CHECK(!route->IsRunning);
    CHECK(Plan_Route_Count(routes, 1) == 1);
    CHECK(Plan_Route_Count(routes, 2) == 0);

    /*
    ** The same key as the last order is ignored.
    */
    CHECK(!Plan_Add_Order(routes, 10, 1, Move_To(1), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Find_Route(routes, 10)->OrderCount == 1);

    /*
    ** QMOVE becomes MOVE.
    */
    CHECK(Plan_Add_Order(routes, 10, 1, Order(PLAN_MISSION_QMOVE, 0, Cell_Target(2)), PLAN_MAX_ROUTES_PER_HOUSE));
    route = Plan_Find_Route(routes, 10);
    CHECK(route->OrderCount == 2);
    CHECK(route->Orders[1].Mission == PLAN_MISSION_MOVE);

    /*
    ** Nothing may follow a terminal order.
    */
    CHECK(Plan_Add_Order(routes, 10, 1, Order(PLAN_MISSION_GUARD_AREA, Cell_Target(3), 0), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Find_Route(routes, 10)->OrderCount == 3);
    CHECK(!Plan_Add_Order(routes, 10, 1, Move_To(4), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Find_Route(routes, 10)->OrderCount == 3);

    /*
    ** Missions that are not in the list are refused.
    */
    CHECK(!Plan_Add_Order(routes, 11, 1, Order(0, 0, Cell_Target(1)), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(!Plan_Add_Order(routes, 11, 1, Order(15, 0, Cell_Target(1)), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Find_Route(routes, 11) == NULL);

    /*
    ** Orders without a key are refused.
    */
    CHECK(!Plan_Add_Order(routes, 11, 1, Order(PLAN_MISSION_MOVE, 0, 0), PLAN_MAX_ROUTES_PER_HOUSE));

    /*
    ** At most 16 orders.
    */
    PlanRoute full;
    full.Unit = 20;
    full.House = 3;
    for (int index = 0; index < PLAN_MAX_ORDERS; index++) {
        CHECK(Plan_Route_Add_Order(full, Move_To(index + 1)));
    }
    CHECK(full.OrderCount == PLAN_MAX_ORDERS);
    CHECK(!Plan_Route_Can_Add(full));
    CHECK(!Plan_Route_Add_Order(full, Move_To(100)));

    /*
    ** At most max_routes routes per house, but an existing route can still get orders.
    */
    std::vector<PlanRoute> limited;
    CHECK(Plan_Add_Order(limited, 30, 5, Move_To(1), 2));
    CHECK(Plan_Add_Order(limited, 31, 5, Move_To(1), 2));
    CHECK(!Plan_Add_Order(limited, 32, 5, Move_To(1), 2));
    CHECK(Plan_Find_Route(limited, 32) == NULL);
    CHECK(Plan_Add_Order(limited, 30, 5, Move_To(2), 2));
    CHECK(Plan_Find_Route(limited, 30)->OrderCount == 2);
    CHECK(Plan_Add_Order(limited, 33, 6, Move_To(1), 2));

    /*
    ** A route with a loop takes no more orders.
    */
    PlanRoute looped;
    looped.Unit = 40;
    looped.House = 7;
    CHECK(Plan_Route_Add_Order(looped, Move_To(1)));
    CHECK(Plan_Route_Add_Order(looped, Move_To(2)));
    looped.LoopStart = 0;
    CHECK(!Plan_Route_Can_Add(looped));
    CHECK(!Plan_Route_Add_Order(looped, Move_To(3)));
}

static void Test_Commit()
{
    std::vector<PlanRoute> routes;
    CHECK(Plan_Add_Order(routes, 10, 1, Move_To(1), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Add_Order(routes, 10, 1, Move_To(2), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Add_Order(routes, 11, 2, Move_To(1), PLAN_MAX_ROUTES_PER_HOUSE));

    CHECK(Plan_Find_Route(routes, 10)->Committed == 0);
    Plan_Commit_Orders(routes, 1);
    CHECK(Plan_Find_Route(routes, 10)->Committed == 2);
    CHECK(Plan_Find_Route(routes, 11)->Committed == 0);
    CHECK(!Plan_Find_Route(routes, 10)->IsRunning);

    Plan_Commit_Orders(routes, 2);
    CHECK(Plan_Find_Route(routes, 11)->Committed == 1);
}

static void Test_Connect()
{
    /*
    ** A node of the unit's own route makes a loop.
    */
    std::vector<PlanRoute> routes;
    CHECK(Plan_Add_Order(routes, 10, 1, Move_To(1), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Add_Order(routes, 10, 1, Move_To(2), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Add_Order(routes, 10, 1, Move_To(3), PLAN_MAX_ROUTES_PER_HOUSE));

    CHECK(!Plan_Connect_Node(routes, 10, 1, Cell_Target(3), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Find_Route(routes, 10)->LoopStart == -1);

    CHECK(Plan_Connect_Node(routes, 10, 1, Cell_Target(2), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Find_Route(routes, 10)->LoopStart == 1);

    /*
    ** Once there is a loop, a second connect does nothing.
    */
    CHECK(!Plan_Connect_Node(routes, 10, 1, Cell_Target(1), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Find_Route(routes, 10)->LoopStart == 1);

    /*
    ** A route ending in a terminal order cannot loop.
    */
    std::vector<PlanRoute> terminal;
    CHECK(Plan_Add_Order(terminal, 10, 1, Move_To(1), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(
        Plan_Add_Order(terminal, 10, 1, Order(PLAN_MISSION_GUARD_AREA, Cell_Target(2), 0), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(!Plan_Connect_Node(terminal, 10, 1, Cell_Target(1), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Find_Route(terminal, 10)->LoopStart == -1);

    /*
    ** The orders of another route follow from the node to the end.
    */
    std::vector<PlanRoute> source;
    CHECK(Plan_Add_Order(source, 20, 1, Move_To(1), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Add_Order(source, 20, 1, Move_To(2), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Add_Order(source, 20, 1, Move_To(3), PLAN_MAX_ROUTES_PER_HOUSE));

    CHECK(Plan_Connect_Node(source, 21, 1, Cell_Target(2), PLAN_MAX_ROUTES_PER_HOUSE));
    PlanRoute const* copied = Plan_Find_Route(source, 21);
    CHECK(copied != NULL);
    CHECK(copied->OrderCount == 2);
    CHECK(Plan_Order_Key(copied->Orders[0]) == Cell_Target(2));
    CHECK(Plan_Order_Key(copied->Orders[1]) == Cell_Target(3));
    CHECK(copied->LoopStart == -1);
    CHECK(copied->Committed == 0);

    /*
    ** Appending to an existing route keeps its start.
    */
    CHECK(Plan_Add_Order(source, 21, 1, Move_To(10), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Connect_Node(source, 21, 1, Cell_Target(1), PLAN_MAX_ROUTES_PER_HOUSE));
    copied = Plan_Find_Route(source, 21);
    CHECK(copied->OrderCount == 6);
    CHECK(Plan_Order_Key(copied->Orders[0]) == Cell_Target(2));
    CHECK(Plan_Order_Key(copied->Orders[1]) == Cell_Target(3));
    CHECK(Plan_Order_Key(copied->Orders[2]) == Cell_Target(10));
    CHECK(Plan_Order_Key(copied->Orders[3]) == Cell_Target(1));
    CHECK(Plan_Order_Key(copied->Orders[4]) == Cell_Target(2));
    CHECK(Plan_Order_Key(copied->Orders[5]) == Cell_Target(3));

    /*
    ** Only routes of the same house are used.
    */
    CHECK(!Plan_Connect_Node(source, 22, 2, Cell_Target(1), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Find_Route(source, 22) == NULL);

    /*
    ** A loop is copied from its node around and back.
    */
    std::vector<PlanRoute> cycle;
    CHECK(Plan_Add_Order(cycle, 30, 1, Move_To(1), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Add_Order(cycle, 30, 1, Move_To(2), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Add_Order(cycle, 30, 1, Move_To(3), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Add_Order(cycle, 30, 1, Move_To(4), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Connect_Node(cycle, 30, 1, Cell_Target(2), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Find_Route(cycle, 30)->LoopStart == 1);

    /*
    ** From node 3, which is in the loop: 3, 4, 2 and the loop starts at the new 3.
    */
    CHECK(Plan_Add_Order(cycle, 31, 1, Move_To(9), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Connect_Node(cycle, 31, 1, Cell_Target(3), PLAN_MAX_ROUTES_PER_HOUSE));
    copied = Plan_Find_Route(cycle, 31);
    CHECK(copied->OrderCount == 4);
    CHECK(Plan_Order_Key(copied->Orders[0]) == Cell_Target(9));
    CHECK(Plan_Order_Key(copied->Orders[1]) == Cell_Target(3));
    CHECK(Plan_Order_Key(copied->Orders[2]) == Cell_Target(4));
    CHECK(Plan_Order_Key(copied->Orders[3]) == Cell_Target(2));
    CHECK(copied->LoopStart == 1);

    /*
    ** From node 1, before the loop: 1, 2, 3, 4 and the loop starts at the new 2.
    */
    CHECK(Plan_Connect_Node(cycle, 32, 1, Cell_Target(1), PLAN_MAX_ROUTES_PER_HOUSE));
    copied = Plan_Find_Route(cycle, 32);
    CHECK(copied->OrderCount == 4);
    CHECK(Plan_Order_Key(copied->Orders[0]) == Cell_Target(1));
    CHECK(Plan_Order_Key(copied->Orders[1]) == Cell_Target(2));
    CHECK(Plan_Order_Key(copied->Orders[2]) == Cell_Target(3));
    CHECK(Plan_Order_Key(copied->Orders[3]) == Cell_Target(4));
    CHECK(copied->LoopStart == 1);

    /*
    ** A route that has a loop, or ends in a terminal order, takes nothing.
    */
    CHECK(!Plan_Connect_Node(cycle, 30, 1, Cell_Target(1), PLAN_MAX_ROUTES_PER_HOUSE));
    std::vector<PlanRoute> blocked;
    CHECK(Plan_Add_Order(blocked, 40, 1, Move_To(1), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Add_Order(blocked, 40, 1, Order(PLAN_MISSION_GUARD_AREA, Cell_Target(2), 0), PLAN_MAX_ROUTES_PER_HOUSE));
    /*
    ** The route that receives the orders is the one that may not end in a terminal order.
    */
    CHECK(Plan_Add_Order(blocked, 41, 1, Move_To(9), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Add_Order(blocked, 41, 1, Order(PLAN_MISSION_ENTER, 0, Object_Target(3)), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(!Plan_Connect_Node(blocked, 41, 1, Cell_Target(1), PLAN_MAX_ROUTES_PER_HOUSE));
    CHECK(Plan_Find_Route(blocked, 41)->OrderCount == 2);

    /*
    ** Cut off at 16 orders: the orders that fit are added, but there is no loop.
    */
    std::vector<PlanRoute> cut;
    for (int index = 0; index < 10; index++) {
        CHECK(Plan_Add_Order(cut, 50, 1, Move_To(index + 1), PLAN_MAX_ROUTES_PER_HOUSE));
    }
    CHECK(Plan_Add_Order(cut, 51, 1, Move_To(100), PLAN_MAX_ROUTES_PER_HOUSE));
    PlanRoute longSource;
    longSource.Unit = 53;
    longSource.House = 1;
    for (int index = 0; index < PLAN_MAX_ORDERS; index++) {
        CHECK(Plan_Route_Add_Order(longSource, Move_To(300 + index)));
    }
    longSource.LoopStart = 2;
    cut.push_back(longSource);
    CHECK(Plan_Connect_Node(cut, 50, 1, Cell_Target(300 + 2), PLAN_MAX_ROUTES_PER_HOUSE));
    PlanRoute const* cutRoute = Plan_Find_Route(cut, 50);
    CHECK(cutRoute->OrderCount == PLAN_MAX_ORDERS);
    CHECK(Plan_Order_Key(cutRoute->Orders[10]) == Cell_Target(300 + 2));
    CHECK(Plan_Order_Key(cutRoute->Orders[15]) == Cell_Target(300 + 7));
    CHECK(cutRoute->LoopStart == -1);
}

static void Test_Delete()
{
    /*
    ** Removing an order before the running one is not the running order.
    */
    PlanRoute route;
    route.Unit = 10;
    route.House = 1;
    route.IsRunning = true;
    CHECK(Plan_Route_Add_Order(route, Move_To(1)));
    CHECK(Plan_Route_Add_Order(route, Move_To(2)));
    CHECK(Plan_Route_Add_Order(route, Move_To(3)));
    CHECK(Plan_Route_Add_Order(route, Move_To(4)));
    route.Committed = 4;

    PlanDeleteResult result = Plan_Route_Delete_Key(route, Cell_Target(2));
    CHECK(result.Removed);
    CHECK(!result.RunningRemoved);
    CHECK(!result.HasNext);
    CHECK(!result.Emptied);
    CHECK(route.OrderCount == 3);
    CHECK(route.Committed == 3);
    CHECK(route.LoopStart == -1);
    CHECK(route.IsRunning);
    CHECK(Plan_Order_Key(route.Orders[0]) == Cell_Target(1));
    CHECK(Plan_Order_Key(route.Orders[1]) == Cell_Target(3));
    CHECK(Plan_Order_Key(route.Orders[2]) == Cell_Target(4));

    /*
    ** Removing the running order leaves the next one to start at once.
    */
    result = Plan_Route_Delete_Key(route, Cell_Target(1));
    CHECK(result.Removed);
    CHECK(result.RunningRemoved);
    CHECK(result.HasNext);
    CHECK(!result.Emptied);
    CHECK(route.OrderCount == 2);
    CHECK(route.Committed == 2);
    CHECK(!route.IsRunning);
    CHECK(Plan_Order_Key(route.Orders[0]) == Cell_Target(3));

    /*
    ** Removing an order that is not there changes nothing.
    */
    result = Plan_Route_Delete_Key(route, Cell_Target(99));
    CHECK(!result.Removed);
    CHECK(route.OrderCount == 2);
    CHECK(route.Committed == 2);

    /*
    ** Removing every order empties the route.
    */
    PlanRoute single;
    single.Unit = 11;
    single.IsRunning = true;
    CHECK(Plan_Route_Add_Order(single, Move_To(5)));
    single.Committed = 1;
    result = Plan_Route_Delete_Key(single, Cell_Target(5));
    CHECK(result.Removed);
    CHECK(result.RunningRemoved);
    CHECK(!result.HasNext);
    CHECK(result.Emptied);
    CHECK(single.OrderCount == 0);
    CHECK(!single.IsRunning);

    /*
    ** Repeated keys are all removed.
    */
    PlanRoute repeat;
    repeat.Unit = 12;
    CHECK(Plan_Route_Add_Order(repeat, Move_To(1)));
    CHECK(Plan_Route_Add_Order(repeat, Move_To(2)));
    CHECK(Plan_Route_Add_Order(repeat, Move_To(1)));
    repeat.Committed = 3;
    result = Plan_Route_Delete_Key(repeat, Cell_Target(1));
    CHECK(result.Removed);
    CHECK(!result.RunningRemoved);
    CHECK(repeat.OrderCount == 1);
    CHECK(repeat.Committed == 1);
    CHECK(Plan_Order_Key(repeat.Orders[0]) == Cell_Target(2));

    /*
    ** The order at LoopStart is replaced by the next one in the loop.
    */
    PlanRoute loop;
    loop.Unit = 13;
    CHECK(Plan_Route_Add_Order(loop, Move_To(1)));
    CHECK(Plan_Route_Add_Order(loop, Move_To(2)));
    CHECK(Plan_Route_Add_Order(loop, Move_To(3)));
    CHECK(Plan_Route_Add_Order(loop, Move_To(4)));
    loop.Committed = 4;
    loop.LoopStart = 1;
    result = Plan_Route_Delete_Key(loop, Cell_Target(2));
    CHECK(result.Removed);
    CHECK(loop.OrderCount == 3);
    CHECK(loop.Committed == 3);
    CHECK(loop.LoopStart == 1);
    CHECK(Plan_Order_Key(loop.Orders[1]) == Cell_Target(3));

    /*
    ** Removing an order before the loop moves LoopStart down.
    */
    PlanRoute prefix;
    prefix.Unit = 14;
    CHECK(Plan_Route_Add_Order(prefix, Move_To(1)));
    CHECK(Plan_Route_Add_Order(prefix, Move_To(2)));
    CHECK(Plan_Route_Add_Order(prefix, Move_To(3)));
    CHECK(Plan_Route_Add_Order(prefix, Move_To(4)));
    prefix.Committed = 4;
    prefix.LoopStart = 2;
    result = Plan_Route_Delete_Key(prefix, Cell_Target(1));
    CHECK(result.Removed);
    CHECK(prefix.OrderCount == 3);
    CHECK(prefix.Committed == 3);
    CHECK(prefix.LoopStart == 1);
    CHECK(Plan_Order_Key(prefix.Orders[1]) == Cell_Target(3));

    /*
    ** Fewer than two orders left in the loop is no loop.
    */
    PlanRoute shortLoop;
    shortLoop.Unit = 15;
    CHECK(Plan_Route_Add_Order(shortLoop, Move_To(1)));
    CHECK(Plan_Route_Add_Order(shortLoop, Move_To(2)));
    CHECK(Plan_Route_Add_Order(shortLoop, Move_To(3)));
    shortLoop.Committed = 3;
    shortLoop.LoopStart = 1;
    result = Plan_Route_Delete_Key(shortLoop, Cell_Target(2));
    CHECK(result.Removed);
    CHECK(shortLoop.OrderCount == 2);
    CHECK(shortLoop.LoopStart == -1);

    /*
    ** Not running: removing the first order does not count as the running order.
    */
    PlanRoute idle;
    idle.Unit = 16;
    CHECK(Plan_Route_Add_Order(idle, Move_To(1)));
    CHECK(Plan_Route_Add_Order(idle, Move_To(2)));
    idle.Committed = 2;
    result = Plan_Route_Delete_Key(idle, Cell_Target(1));
    CHECK(result.Removed);
    CHECK(!result.RunningRemoved);
    CHECK(!result.HasNext);
    CHECK(idle.OrderCount == 1);
    CHECK(idle.Committed == 1);

    /*
    ** An uncommitted next order does not start.
    */
    PlanRoute uncommitted;
    uncommitted.Unit = 17;
    uncommitted.IsRunning = true;
    CHECK(Plan_Route_Add_Order(uncommitted, Move_To(1)));
    CHECK(Plan_Route_Add_Order(uncommitted, Move_To(2)));
    uncommitted.Committed = 1;
    result = Plan_Route_Delete_Key(uncommitted, Cell_Target(1));
    CHECK(result.Removed);
    CHECK(result.RunningRemoved);
    CHECK(!result.HasNext);
    CHECK(uncommitted.OrderCount == 1);
    CHECK(uncommitted.Committed == 0);
    CHECK(!uncommitted.IsRunning);
}

static void Test_Finish()
{
    /*
    ** Without a loop the finished order is removed, and Committed goes down.
    */
    PlanRoute route;
    route.Unit = 10;
    CHECK(Plan_Route_Add_Order(route, Move_To(1)));
    CHECK(Plan_Route_Add_Order(route, Move_To(2)));
    CHECK(Plan_Route_Add_Order(route, Move_To(3)));
    route.Committed = 3;
    route.IsRunning = true;
    Plan_Route_Advance_First(route);
    CHECK(route.OrderCount == 2);
    CHECK(route.Committed == 2);
    CHECK(route.LoopStart == -1);
    CHECK(route.IsRunning);
    CHECK(Plan_Order_Key(route.Orders[0]) == Cell_Target(2));

    /*
    ** With a loop that starts later, the index of the loop goes down.
    */
    route.LoopStart = 1;
    Plan_Route_Advance_First(route);
    CHECK(route.OrderCount == 1);
    CHECK(route.Committed == 1);
    CHECK(route.LoopStart == 0);
    CHECK(Plan_Order_Key(route.Orders[0]) == Cell_Target(3));

    /*
    ** With a loop from the start, the finished order goes to the end and stays committed.
    */
    PlanRoute loop;
    loop.Unit = 11;
    CHECK(Plan_Route_Add_Order(loop, Move_To(1)));
    CHECK(Plan_Route_Add_Order(loop, Move_To(2)));
    CHECK(Plan_Route_Add_Order(loop, Move_To(3)));
    loop.Committed = 3;
    loop.LoopStart = 0;
    loop.IsRunning = true;
    for (int index = 0; index < 7; index++) {
        Plan_Route_Advance_First(loop);
        CHECK(loop.OrderCount == 3);
        CHECK(loop.Committed == 3);
        CHECK(loop.LoopStart == 0);
    }
    CHECK(Plan_Order_Key(loop.Orders[0]) == Cell_Target(2));
    CHECK(Plan_Order_Key(loop.Orders[1]) == Cell_Target(3));
    CHECK(Plan_Order_Key(loop.Orders[2]) == Cell_Target(1));

    /*
    ** An empty route is left alone.
    */
    PlanRoute empty;
    empty.Unit = 12;
    Plan_Route_Advance_First(empty);
    CHECK(empty.OrderCount == 0);
    CHECK(empty.LoopStart == -1);
    CHECK(empty.Committed == 0);
}

int main()
{
    Test_Orders();
    Test_Add();
    Test_Commit();
    Test_Connect();
    Test_Delete();
    Test_Finish();
    if (Errors == 0) {
        printf("All planning route tests passed\n");
    }
    return Errors != 0;
}