//
// Created by Enno Adler on 22.04.25.
//

#include "test.h"

#include "type_definitions.hpp"
#include "prints.hpp"

using namespace sdsl;
using namespace std;

int test_graph(HyperGraph& graph)
{
    Edge edge1 = {1, 3, 4, 2};
    Edge edge2 = {3, 4, 2};
    Edge edge3 = {4};
    Edge edge4 = {1, 3, 4, 0};
    Edge edge5 = {4};
    vector<Edge> edges = {edge1, edge2, edge3, edge4, edge5};
    graph.edges = edges;
    graph.edge_count = edges.size();
    graph.node_range = 5;
    cout << "Graph" << endl;
    print_edge(&edge1);
    print_edge(&edge2);
    print_edge(&edge3);
    print_edge(&edge4);
    print_edge(&edge5);
    return 0;
}


