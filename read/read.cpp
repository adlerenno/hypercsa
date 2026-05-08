//
// Created by Enno Adler on 02.04.25.
//

#include "read.hpp"

#include <algorithm>

#include <sdsl/int_vector.hpp>
#include <sdsl/enc_vector.hpp>
#include <sdsl/bit_vectors.hpp>
#include <sdsl/rank_support.hpp>
#include <sdsl/select_support.hpp>
#include <utility>

#include "util/type_definitions.hpp"
#include "prints.hpp"

using namespace sdsl;
using namespace std;

bool read_edges_equal(CompressedHyperGraph &graph, Index edge1, Index edge2)
{
    if (edge1 == edge2)
        return true;
    Index pos = graph.PSI[edge1];
    while (pos != edge1)
    {
        if (pos == edge2)
            return true;
        pos = graph.PSI[pos];
    }
    return false;
}

struct SearchInterval {
    uint64_t lower_bound;
    uint64_t higher_bound;
    uint64_t index; // Contains the position in the query we are currently looking for.

    SearchInterval(uint64_t low, uint64_t high, uint64_t idx)
            : lower_bound(low), higher_bound(high), index(idx) {}

    void print() const {
        std::cout << "Index: " << index
                  << ", Lower Bound: " << lower_bound
                  << ", Higher Bound: " << higher_bound << std::endl;
    }
};


int binary_search_left_jumps(enc_vector<> *psi, uint64_t *from, const uint64_t *to)
{
    uint64_t low = *from, middle, high = *to;
    while (low < high) {
        middle = (low) + ((high) - (low)) / 2;
        if ((*psi)[middle] <= middle) // Backwards jump criteria.
            low = middle + 1;
        else
            high = middle;
    }
    *from = low;
    return 0;
}

int find_exact_next_interval(enc_vector<> *psi, uint64_t *from, uint64_t *to, uint64_t interval_start, uint64_t interval_end) {
    // Solution by ChatGPT, but distance may be very inefficient.
    // Finding `low` (smallest index where psi[low] >= next_from)
    auto low_it = std::lower_bound(psi->begin() + (*from), psi->begin() + (*to), interval_start);
    int low = std::distance(psi->begin(), low_it);

    // Finding `high` (smallest index where psi[high] > next_to)
    auto high_it = std::upper_bound(psi->begin() + (*from), psi->begin() + (*to), interval_end);
    int high = std::distance(psi->begin(), high_it);
    *from = low;
    *to = high;
    return low < high;
}

Edge decompress_edge(enc_vector<> *psi, rank_support_v<1>& rank_d, select_support_mcl<1> &node_select, uint64_t index) {
    vector<int64_t> nodes;
    size_t j = (*psi)[index];
    while (j != index)
    {
        nodes.push_back((int64_t) rank_d(j+1)-1);
        j = (*psi)[j];
    }
    nodes.push_back((int64_t) rank_d(index+1)-1);
    Edge e = Edge(nodes.size(), 0, 64);
    for (Index i = 0; i < nodes.size(); i++)
    { e[i] = node_select(nodes[i]); } // Translate back using node-select
    //copy(nodes.begin(), nodes.end(), e.begin());
    return e;
}

#define EXACT 0
#define CONTAINS 1
EdgeList query_perform(CompressedHyperGraph& g, Edge& query)
{
    // initialize structures for search.
    rank_support_v<1> rank_d(&g.D);
    select_support_mcl<1> select_d(&g.D);
    rank_support_v<1> rank_node(&g.N);
    select_support_mcl<1> select_node(&g.N);
    EdgeList edge_list;

    // Sort the query for processing.
    sort(query.begin(), query.end());
    for (int i=0; i < query.size(); i++)
    {
        if (g.N[query[i]] == 0)
            return edge_list; // Node is unconnected --> No result.
        query[i] = rank_node(query[i])+1; // Add 1, as also the compression is 1-based on nodes.
        // Translate query using n vector.
    }

    // Find interval for node query[0].
    uint64_t from, to;
    from = select_d(query[0]), to = select_d(query[0]+1);

    // Goal: Find the interval that matches query[1] and the set of intervals that point to nodes lower than query[1].
    for (uint64_t i = 1; i < query.size(); i++)
    {
        uint64_t next_from = select_d(query[i]), next_to = select_d(query[i]+1);
        int res = find_exact_next_interval(&g.PSI, &from, &to, next_from, next_to);
        if (res == 0)
            return edge_list; // No results found. Return an empty list.
        from = g.PSI[from];
        to = g.PSI[to-1]+1; //-1 +1 for staying in intervall and then extend it afterward.
    }

    uint64_t next_from = select_d(query[0]), next_to = select_d(query[0]+1);
    for (uint64_t i = from; i < to; i++) // to is inclusive here in the current implementation
    {
        if (next_from <= g.PSI[i] && g.PSI[i] < next_to) // <= i) // Check if edge has no further nodes (Psi[i] < i).
            // Need to check psi[i] \in [from, to) to secure that there is no lower node.
        {
            Edge e = decompress_edge(&g.PSI, rank_d, select_node, i); // psi[i] is the smallest index of the edge.
            edge_list.push_back(e);
#ifdef VERBOSE_DEBUG
            print_edge(&e);
#endif
        }
    }
    return edge_list;
}

EdgeList query_perform_contains_correct(CompressedHyperGraph& g, Edge& query)
{
    rank_support_v<1> rank_d(&g.D);
    select_support_mcl<1,1> select_d(&g.D);
    rank_support_v<1> rank_node(&g.N);
    select_support_mcl<1> select_node(&g.N);
    EdgeList edge_list;

    // Sort the query for processing.
    sort(query.begin(), query.end());
    for (int i=0; i < query.size(); i++)
    {
        if (g.N[query[i]] == 0)
            return edge_list; // Node is unconnected --> No result.
        query[i] = rank_node(query[i])+1; // Add 1, as also the compression is 1-based on nodes.
        // Translate query using n vector.
    }

    // Find smallest degree of nodes in query.
    uint64_t min_interval = std::numeric_limits<uint64_t>::max();
    size_t best_start_node_index = 0;
    for (uint64_t i = 0; i < query.size(); i++) {
        uint64_t next_from = select_d(query[i]);
        uint64_t next_to = select_d(query[i] + 1);
        uint64_t interval_size = next_to - next_from;

        if (interval_size < min_interval) {
            min_interval = interval_size;
            best_start_node_index = i;
        }
    }

    //Process each cycle of PSI starting from the interval of the smallest node-degree and check for the occurrence of nodes.
    uint64_t next_from = select_d(query[best_start_node_index]);
    uint64_t next_to = select_d(query[best_start_node_index] + 1);
    for (uint64_t i = next_from; i < next_to; i++)
    {
        uint64_t current_query_position = (best_start_node_index + 1) % query.size();

        uint64_t current_sa_position = g.PSI[i];
        while (current_sa_position != i && current_query_position != best_start_node_index) {
            //__builtin_prefetch((const void *) &g.PSI[g.PSI[current_sa_position]], 0, 0); //One or more steps of Psi ahead?
            uint64_t node = rank_d(current_sa_position+1);
            if (node > query[current_query_position] && current_query_position != 0) // Forward jump is greater than the next query node:
                // this edge does not contain the next query node.
                break; // Faster omit of not correct edge.
            if (node == query[current_query_position])
            {
                current_query_position++;
                current_query_position %= query.size();
            }
            if (g.PSI[current_sa_position] <= current_sa_position && current_query_position != 0)
                // Downward jump only allowed if the check for the next position is the lowest node (aka cur_qer_pos=0)
                // Otherwise, a higher node is never reached by this edge.
                break; // Faster omit of not correct edge.
            current_sa_position = g.PSI[current_sa_position];
        }
        if (current_query_position == best_start_node_index)
        {
            Edge e = decompress_edge(&g.PSI, rank_d, select_node, i);
            edge_list.push_back(e);
#ifdef VERBOSE_DEBUG
            print_edge(&e);
#endif
        }
    }

    return edge_list;
}

EdgeList query(CompressedHyperGraph& graph, Edge query, int type)
{
    switch (type) {
        case EXACT:
            return query_perform(graph, query);
            break;
        case CONTAIN:
            return query_perform_contains_correct(graph, query);
            break;
        default: return {};
    }
}