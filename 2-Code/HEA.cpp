// HEA | C++17 | Single-instance configuration is at the start of main().
#include <optional>
#include <utility>
#include <iostream>
#include <fstream>
#include <vector>
#include <list>
#include <map>
#include <set>
#include <unordered_set>
#include <algorithm>
#include <sstream>
#include <random>
#include <ctime>
#include <cctype>
#include <climits>
#include <cstdlib>
#include <chrono>
#include <numeric>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <numeric>
#include <ostream>
#include <stdexcept>
#include <string>
#include <vector>

// Run options, timing and result statistics.
namespace legacy_batch {
using Clock = std::chrono::high_resolution_clock;
struct Options {
    std::string input, output;
    int capacity = 10, power_capacity = 100, runs = 10, iterations = 100;
    std::uint32_t seed = 20261017u;
    double time_limit = -1.0;
    bool help = false;
};
inline int integer(const std::string& value, const std::string& name) {
    std::size_t end = 0;
    const long long result = std::stoll(value, &end);
    if (end != value.size() || result < 0 || result > 2147483647LL)
        throw std::runtime_error("Invalid " + name + ": " + value);
    return static_cast<int>(result);
}
inline Options parse(int argc, char** argv, int default_runs = 10) {
    Options options;
    options.runs = default_runs;
    for (int i = 1; i < argc; ++i) {
        const std::string key = argv[i];
        if (key == "--help" || key == "-h") { options.help = true; continue; }
        if (key.compare(0, 2, "--") != 0) {
            if (!options.input.empty()) throw std::runtime_error("Only one input file is allowed.");
            options.input = key;
            continue;
        }
        if (i + 1 >= argc) throw std::runtime_error("Missing value for " + key);
        const std::string value = argv[++i];
        if (key == "--output") options.output = value;
        else if (key == "--capacity") options.capacity = integer(value, key);
        else if (key == "--power-capacity") options.power_capacity = integer(value, key);
        else if (key == "--runs") options.runs = integer(value, key);
        else if (key == "--iterations") options.iterations = integer(value, key);
        else if (key == "--seed") {
            std::size_t end = 0;
            const unsigned long long seed = std::stoull(value, &end);
            if (value.empty() || value[0] == '-' || end != value.size() || seed > 4294967295ULL)
                throw std::runtime_error("Invalid --seed.");
            options.seed = static_cast<std::uint32_t>(seed);
        } else if (key == "--time-limit") {
            std::size_t end = 0;
            options.time_limit = std::stod(value, &end);
            if (end != value.size() || !std::isfinite(options.time_limit) || options.time_limit <= 0.0)
                throw std::runtime_error("--time-limit must be finite and positive.");
        } else throw std::runtime_error("Unknown option: " + key);
    }
    if (!options.help && options.input.empty()) throw std::runtime_error("Input file is required.");
    if (options.capacity <= 0 || options.power_capacity <= 0 || options.runs <= 0)
        throw std::runtime_error("Capacities and --runs must be positive.");
    return options;
}
struct DeadlineState {
    Clock::time_point start;
    double limit = -1.0;
    bool active = false;
    unsigned int checks = 0;
};
inline DeadlineState& deadline_state() { static DeadlineState value; return value; }
inline void start_deadline(Clock::time_point start, double seconds) {
    DeadlineState& state = deadline_state();
    state.start = start;
    state.limit = seconds;
    state.active = true;
    state.checks = 0;
}
inline double elapsed() {
    return std::chrono::duration<double>(Clock::now() - deadline_state().start).count();
}
inline bool expired() {
    const DeadlineState& state = deadline_state();
    return state.active && state.limit >= 0.0 && elapsed() >= state.limit;
}
struct DeadlineReached {};
inline void check_deadline() {
    // Poll inside long neighborhoods without making a clock call for every event.
    if ((++deadline_state().checks & 255u) == 0u && expired()) throw DeadlineReached();
}
inline void require_time() { if (expired()) throw DeadlineReached(); }
inline void stop_deadline() { deadline_state().active = false; }

inline void write_summary(std::ostream& out, const std::vector<int>& profits,
                          const std::vector<double>& times,
                          const std::vector<double>& ttbs,
                          const std::string& label = "Runs") {
    if (profits.empty() || profits.size() != times.size() || profits.size() != ttbs.size())
        throw std::runtime_error("Cannot summarize empty or mismatched run vectors.");
    const double count = static_cast<double>(profits.size());
    const double average = std::accumulate(profits.begin(), profits.end(), 0.0) / count;
    double square_sum = 0.0;
    for (int profit : profits) square_sum += (profit - average) * (profit - average);
    const double total_time = std::accumulate(times.begin(), times.end(), 0.0);
    out << std::setprecision(12)
        << "\n=============== Final Summary (" << profits.size() << ' ' << label << ") ===============\n"
        << "Best Profit: " << *std::max_element(profits.begin(), profits.end()) << '\n'
        << "Worst Profit: " << *std::min_element(profits.begin(), profits.end()) << '\n'
        << "Average Profit: " << average << '\n'
        << "Standard Deviation: " << std::sqrt(square_sum / count) << '\n'
        << "Standard Deviation Convention: population (divide by N)\n"
        << "Total Time: " << total_time << " seconds\n"
        << "Average Time: " << total_time / count << " seconds\n"
        << "Minimum Time to Best: " << *std::min_element(ttbs.begin(), ttbs.end()) << " seconds\n"
        << "Maximum Time to Best: " << *std::max_element(ttbs.begin(), ttbs.end()) << " seconds\n"
        << "Average Time to Best: " << std::accumulate(ttbs.begin(), ttbs.end(), 0.0) / count << " seconds\n"
        << "=======================================================\n";
}
} // namespace legacy_batch


using namespace std;

// BEGIN TIME_TO_BEST_TRACKER
// Retain the first strictly best feasible assignment throughout the whole run.
// This also permits safe deadline exits during initialization or local search.
namespace best_solution_timing {
using Clock = std::chrono::high_resolution_clock;
struct State {
    Clock::time_point start;
    int best_profit = 0;
    double best_seconds = 0.0;
    bool active = false;
    std::vector<int> best_assignment;
};
inline State& state() { static State value; return value; }
inline void reset(Clock::time_point start, int count) {
    State& value = state();
    value.start = start;
    value.best_profit = 0;
    value.best_seconds = 0.0;
    value.active = true;
    value.best_assignment.assign(count, -1);
}
inline void observe(int feasible_profit, const std::vector<int>& assignment) {
    State& value = state();
    if (!value.active || feasible_profit <= value.best_profit) return;
    const Clock::time_point found_at = Clock::now();
    value.best_profit = feasible_profit;
    value.best_assignment = assignment;
    value.best_seconds = std::max(0.0, std::chrono::duration<double>(found_at - value.start).count());
}
inline double seconds() { return state().best_seconds; }
inline int bestProfit() { return state().best_profit; }
} // namespace best_solution_timing
// END TIME_TO_BEST_TRACKER


struct Task {
	int id;					
	int start;				
	int end;				
	int usage;				
	int power;              
	int profit;				
	vector<int> resources; 	
	int first_event;       	
	int last_event;        	
};


struct Move {
	int task_idx;					
	int resource_idx;				
	int type; 						// 0: add, 1: remove
	int delta_profit;				
	long long delta_violation;		
};



struct Individual {
	vector<int> assignment;			
	int profit;					
	Individual() : profit(0) {}
	Individual(int n) : assignment(n, -1), profit(0) {}
};


vector<Individual> population;
int best_individual_index; 		


int capacity;						
int power_capacity;					
int num_tasks, num_resources;		
vector<Task> tasks;
vector<int> event_points;			

mt19937 rng(time(0));

const int POP_SIZE = 20;				
const int MAX_GENERATIONS = 100;		

double gpx_prob = 0.5;				
double backbone_prob = 0.5;		
int q1 = 0; 					
int q2 = 0; 						

vector<vector<int>> resource_usage; 		
vector<vector<int>> resource_power_usage;	
vector<int> current_assignment; 		
int current_profit;					
long long total_violation;			
vector<vector<int>> tabu_tenure;	
int current_iter;							
vector<int> best_feasible_assignment;	
int best_feasible_profit;			


string trim(const string& str);
void readInputFile(const string& filename);
void discretizeTimePoints();
void updateResourceUsageAndViolation(const vector<int>& assignment);
void greedyInitialization(vector<int>& out_assignment, int& out_profit);
Individual tabuSearch(const Individual& initial_ind, int max_iterations, int T);
void initializePopulation();
pair<int, int> select_parents();
bool checkAddForChild(int task_idx, int r_idx, const vector<vector<int>>& resource_usage_child, const vector<vector<int>>& resource_power_usage_child);
void applyAddForChild(int task_idx, int r_idx, vector<vector<int>>& resource_usage_child, vector<vector<int>>& resource_power_usage_child);
Individual GPX_crossover(const Individual& parent1, const Individual& parent2);
Individual backbone_crossover(const Individual& parent1, const Individual& parent2);
pair<Individual, string> choose_crossover(const Individual& parent1, const Individual& parent2);
void update_crossover_probabilities(const string& crossover_type);
void updatePopulation(const Individual& child, const string& crossover_type);




string trim(const string& str) {
	size_t start = str.find_first_not_of(" \t\r\n");
	size_t end = str.find_last_not_of(" \t\r\n");
	if (start == string::npos || end == string::npos) 
		return "";
	return str.substr(start, end - start + 1);
}

void readInputFile(const string& filename) {
	ifstream fin(filename);
	if (!fin) {
		cerr << "Cannot open file: " << filename << endl;
		exit(1);
	}
	string line;
	tasks.clear();
	while (getline(fin, line)) {
		line = trim(line);
		if (line.empty() || line[0] == '#') continue;
		vector<string> tokens;
		string token;
		int paren_count = 0;
		string current = "";
		for (char c : line) {
			if (c == '(' || c == '[') paren_count++;
			if (c == ')' || c == ']') paren_count--;
		
			if (c == ',' && paren_count == 0) {
				tokens.push_back(trim(current));
				current = "";
			} else {
				current += c;
			}
		}
		tokens.push_back(trim(current));
        
		if (tokens.size() < 5) {
			cerr << "Invalid input format (expected at least 5 tokens, got " << tokens.size() << "): " << line << endl;
			continue;
		}
		Task task;
		try {
			task.id = stoi(tokens[0]);
			string interval = tokens[1];
			interval.erase(remove_if(interval.begin(), interval.end(), 
							[](char c) { return c=='(' || c==')' || c=='[' || c==']'; }), 
							interval.end());
			size_t pos = interval.find(',');
			if (pos == string::npos) {
				cerr << "Invalid interval format: " << tokens[1] << endl;
				continue;
			}
			string start_str = trim(interval.substr(0, pos));
			string end_str = trim(interval.substr(pos + 1));
			task.start = stoi(start_str);
			task.end = stoi(end_str);
			task.usage = stoi(tokens[2]);
			string res_str = tokens[3];
			res_str.erase(remove_if(res_str.begin(), res_str.end(),
							[](char c) { return c=='(' || c==')' || c=='[' || c==']'; }),
							res_str.end());
			istringstream ss_res(res_str);
			string res_token;
			while (getline(ss_res, res_token, ',')) {
				res_token = trim(res_token);
				if (!res_token.empty()) {
					task.resources.push_back(stoi(res_token) - 1);
				}
			}
			task.profit = stoi(tokens[4]);
            
            if (tokens.size() >= 6) {
                task.power = stoi(tokens[5]);
            } else {
                task.power = 1; 
            }

			tasks.push_back(task);
		} catch (const exception& e) {
			cerr << "Error parsing line: " << line << " - " << e.what() << endl;
		}
	}
	num_tasks = tasks.size();
	unordered_set<int> all_resources;
	for (const auto& task : tasks) {
		for (int r : task.resources) {
			all_resources.insert(r);
		}
	}
	num_resources = all_resources.empty() ? 0 : *max_element(all_resources.begin(), all_resources.end()) + 1;
}


void discretizeTimePoints() {
	unordered_set<int> time_set;
	for (const auto& t : tasks) {
		time_set.insert(t.start);
		time_set.insert(t.end);
	}
	event_points.assign(time_set.begin(), time_set.end());
	sort(event_points.begin(), event_points.end());

	for (auto& t : tasks) {
		auto it_start = lower_bound(event_points.begin(), event_points.end(), t.start);
		auto it_end = lower_bound(event_points.begin(), event_points.end(), t.end);
		t.first_event = distance(event_points.begin(), it_start);
		t.last_event = distance(event_points.begin(), it_end) - 1;
	}
}


void updateResourceUsageAndViolation(const vector<int>& assignment) {
	resource_usage.assign(num_resources, vector<int>(event_points.size(), 0));
	resource_power_usage.assign(num_resources, vector<int>(event_points.size(), 0));
    
	current_profit = 0;
	total_violation = 0;

	for (int i = 0; i < num_tasks; ++i) {
        legacy_batch::check_deadline();
		if (assignment[i] != -1) {
			const auto& task = tasks[i];
			int r_idx = assignment[i];
			for (int k = task.first_event; k <= task.last_event; ++k) {
        legacy_batch::check_deadline();
				resource_usage[r_idx][k] += task.usage;
				resource_power_usage[r_idx][k] += task.power;
			}
			current_profit += task.profit;
		}
	}

	for (int r = 0; r < num_resources; ++r) {
        legacy_batch::check_deadline();
		for (size_t t = 0; t < event_points.size(); ++t) { 
        legacy_batch::check_deadline();
            if (resource_usage[r][t] > capacity) {
                total_violation += (resource_usage[r][t] - capacity);
            }
            if (resource_power_usage[r][t] > power_capacity) {
                total_violation += (resource_power_usage[r][t] - power_capacity);
            }
        }
    }
}


void greedyInitialization(vector<int>& out_assignment, int& out_profit) {
    out_assignment.assign(num_tasks, -1);
    out_profit = 0;
    
    vector<vector<int>> temp_usage(num_resources, vector<int>(event_points.size(), 0));
    vector<vector<int>> temp_power_usage(num_resources, vector<int>(event_points.size(), 0));
    
    vector<int> task_ids(num_tasks);
    iota(task_ids.begin(), task_ids.end(), 0);
    
	auto density = [&](int task_id) {
		double duration = tasks[task_id].end - tasks[task_id].start;
		return tasks[task_id].profit / (tasks[task_id].usage * duration);
	};
    
    const int k = 5; 

    while (!task_ids.empty()) {
        legacy_batch::check_deadline();
        sort(task_ids.begin(), task_ids.end(), [&](int a, int b) {
			//return tasks[a].end < tasks[b].end;
			return tasks[a].profit > tasks[b].profit;
			//return density(a) > density(b);
		});
        
        int n = min(k, (int)task_ids.size());
        uniform_int_distribution<> dist(0, n - 1);
        int rand_candidate_index = dist(rng); 
        int task_idx = task_ids[rand_candidate_index]; 

        vector<int> shuffled_resources = tasks[task_idx].resources;
        shuffle(shuffled_resources.begin(), shuffled_resources.end(), rng);
        
        for (int r_idx : shuffled_resources) {
        legacy_batch::check_deadline();
            bool possible = true;
            const auto& task = tasks[task_idx];
            for (int time_k = task.first_event; time_k <= task.last_event; ++time_k) {
        legacy_batch::check_deadline();
                if (temp_usage[r_idx][time_k] + task.usage > capacity) {
                    possible = false;
                    break;
                }
                if (temp_power_usage[r_idx][time_k] + task.power > power_capacity) {
                    possible = false;
                    break;
                }
            }
            
            if (possible) {
                for (int time_k = task.first_event; time_k <= task.last_event; ++time_k) {
        legacy_batch::check_deadline();
                    temp_usage[r_idx][time_k] += task.usage;
                    temp_power_usage[r_idx][time_k] += task.power; 
                }
                out_assignment[task_idx] = r_idx;
                out_profit += tasks[task_idx].profit;
                best_solution_timing::observe(out_profit, out_assignment);
                break; 
            }
        }
        
        task_ids.erase(task_ids.begin() + rand_candidate_index);
    }
}


void perturbation(int L) {
    vector<int> assigned_tasks_idx;
    for(int i = 0; i < num_tasks; ++i) {
        legacy_batch::check_deadline();
    	if (current_assignment[i] != -1) {
    		assigned_tasks_idx.push_back(i);
		}
	}
		
    shuffle(assigned_tasks_idx.begin(), assigned_tasks_idx.end(), rng);

    for (int i = 0; i < min((int)assigned_tasks_idx.size(), L); ++i) {
        legacy_batch::check_deadline();
        const auto& task = tasks[assigned_tasks_idx[i]];
        int r_idx = current_assignment[assigned_tasks_idx[i]];
        for (int k = task.first_event; k <= task.last_event; ++k) {
        legacy_batch::check_deadline();
        	resource_usage[r_idx][k] -= task.usage;
        	resource_power_usage[r_idx][k] -= task.power;
		}
        current_assignment[assigned_tasks_idx[i]] = -1;
        current_profit -= task.profit;
    }

    vector<int> unassigned_tasks_idx;
    for(int i=0; i < num_tasks; ++i) {
        legacy_batch::check_deadline();
    	if(current_assignment[i] == -1){
    		unassigned_tasks_idx.push_back(i);
		}
	} 
    shuffle(unassigned_tasks_idx.begin(), unassigned_tasks_idx.end(), rng);
    
    for(int task_idx : unassigned_tasks_idx) {
        legacy_batch::check_deadline();
        for(int r_idx : tasks[task_idx].resources) {
        legacy_batch::check_deadline();
            const auto& task = tasks[task_idx];
            bool possible = true;
            for (int k = task.first_event; k <= task.last_event; ++k) {
        legacy_batch::check_deadline();
                if (resource_usage[r_idx][k] + task.usage > capacity) { 
					possible = false; 
					break; 
				}
				if (resource_power_usage[r_idx][k] + task.power > power_capacity) {
                    possible = false;
                    break;
                }
            }
            if(possible){
                for (int k = task.first_event; k <= task.last_event; ++k) {
        legacy_batch::check_deadline();
                	resource_usage[r_idx][k] += task.usage;
                	resource_power_usage[r_idx][k] += task.power;
				}
                current_assignment[task_idx] = r_idx;
                current_profit += task.profit;
                break;
            }
        }
    }
    updateResourceUsageAndViolation(current_assignment);
    tabu_tenure.assign(num_tasks, vector<int>(num_resources, 0));
}


Individual tabuSearch(const Individual& initial_ind, int max_iterations, int T) {
    current_assignment = initial_ind.assignment;
    updateResourceUsageAndViolation(current_assignment);
    
    best_feasible_assignment = (total_violation == 0) ? current_assignment : vector<int>(num_tasks, -1);
    best_feasible_profit = (total_violation == 0) ? current_profit : 0;
    best_solution_timing::observe(best_feasible_profit, best_feasible_assignment);
    
    double phi = 1;
    int non_improve_count = 0;
    int L0 = max(1, (int)(0.05 * num_tasks));					
    int Lmax = max(1, (int)(0.5 * num_tasks));				
    const int a = 7;
    
    tabu_tenure.assign(num_tasks, vector<int>(num_resources, 0));

    for (current_iter = 1; current_iter <= max_iterations; ++current_iter) {
        legacy_batch::check_deadline();
        Move best_move = {-1, -1, -1, 0, 0};
        double best_delta_F = -1e18;
        bool best_move_found = false;

        vector<int> unassigned_idx, assigned_idx;
        for (int i = 0; i < num_tasks; ++i) {
        legacy_batch::check_deadline();
		    if (current_assignment[i] == -1)
		        unassigned_idx.push_back(i);
		    else
		        assigned_idx.push_back(i);
		}
		
		shuffle(unassigned_idx.begin(), unassigned_idx.end(), rng);
		shuffle(assigned_idx.begin(), assigned_idx.end(), rng);

/*
		sort(unassigned_idx.begin(), unassigned_idx.end(), [&](int a, int b) {
			return tasks[a].profit > tasks[b].profit;
		});
		sort(assigned_idx.begin(), assigned_idx.end(), [&](int a, int b) {
			return tasks[a].profit < tasks[b].profit;
		});
*/
        int sample_size = 50;

		// ADD
        for (int i = 0; i < min((int)unassigned_idx.size(), sample_size); ++i) {
        legacy_batch::check_deadline();
            int task_idx = unassigned_idx[i];
            for (int r_idx : tasks[task_idx].resources) {
        legacy_batch::check_deadline();
                long long original_vio = 0, new_vio = 0;
                for (int k = tasks[task_idx].first_event; k <= tasks[task_idx].last_event; ++k) {
        legacy_batch::check_deadline();
                    original_vio += max(0, resource_usage[r_idx][k] - capacity);
                    new_vio += max(0, resource_usage[r_idx][k] + tasks[task_idx].usage - capacity);
                    original_vio += max(0, resource_power_usage[r_idx][k] - power_capacity);
                    new_vio += max(0, resource_power_usage[r_idx][k] + tasks[task_idx].power - power_capacity);
                }
                Move m = {task_idx, r_idx, 0, tasks[task_idx].profit, new_vio - original_vio};
                double delta_F = m.delta_profit - phi * m.delta_violation;
                bool is_tabu = tabu_tenure[m.task_idx][m.resource_idx] > current_iter;
                bool aspiration = (total_violation + m.delta_violation == 0) && (current_profit + m.delta_profit > best_feasible_profit);
                if ((!is_tabu || aspiration) && delta_F > best_delta_F) { 
					best_delta_F = delta_F; 
					best_move = m; 
					best_move_found = true; 
				}
            }
        }
        
        // REMOVE
        for (int i = 0; i < min((int)assigned_idx.size(), sample_size); ++i) {
        legacy_batch::check_deadline();
             int task_idx = assigned_idx[i];
             int r_idx = current_assignment[task_idx];
             long long original_vio = 0, new_vio = 0;
             for (int k = tasks[task_idx].first_event; k <= tasks[task_idx].last_event; ++k) {
        legacy_batch::check_deadline();
                 original_vio += max(0, resource_usage[r_idx][k] - capacity);
                 new_vio += max(0, resource_usage[r_idx][k] - tasks[task_idx].usage - capacity);
                 original_vio += max(0, resource_power_usage[r_idx][k] - power_capacity);
                 new_vio += max(0, resource_power_usage[r_idx][k] - tasks[task_idx].power - power_capacity);
             }
             Move m = {task_idx, r_idx, 1, -tasks[task_idx].profit, new_vio - original_vio};
             double delta_F = m.delta_profit - phi * m.delta_violation;
             bool is_tabu = tabu_tenure[m.task_idx][m.resource_idx] > current_iter;
             bool aspiration = (total_violation + m.delta_violation == 0) && (current_profit + m.delta_profit > best_feasible_profit);
             if ((!is_tabu || aspiration) && delta_F > best_delta_F) { 
			 	best_delta_F = delta_F; 
				best_move = m; 
				best_move_found = true; 
			}
        }

        if (!best_move_found) {
            non_improve_count++;
        } else {
			if (best_move.type == 0) { 
				// Add							
                const auto& task = tasks[best_move.task_idx];
                for (int k = task.first_event; k <= task.last_event; ++k) {
        legacy_batch::check_deadline();
                	resource_usage[best_move.resource_idx][k] += task.usage;
                	resource_power_usage[best_move.resource_idx][k] += task.power;
				}
                current_assignment[best_move.task_idx] = best_move.resource_idx;
            } else { 
            	// Remove
                const auto& task = tasks[best_move.task_idx];
                int r_idx = current_assignment[best_move.task_idx];
                for (int k = task.first_event; k <= task.last_event; ++k) {
        legacy_batch::check_deadline();
                	resource_usage[r_idx][k] -= task.usage;
                	resource_power_usage[r_idx][k] -= task.power;
				}
                current_assignment[best_move.task_idx] = -1;
            }
            current_profit += best_move.delta_profit;
            total_violation += best_move.delta_violation;

            uniform_int_distribution<> dist(0, 9);
            tabu_tenure[best_move.task_idx][best_move.resource_idx] = current_iter + a + dist(rng);
            
            if (total_violation == 0 && current_profit > best_feasible_profit) {
                best_solution_timing::observe(current_profit, current_assignment);
                best_feasible_profit = current_profit;
                best_feasible_assignment = current_assignment;
                non_improve_count = 0;
            } else {
                non_improve_count++;
            }

			if (total_violation > 0) {
				phi *= 1.5;
			}else {
			 	phi = max(phi * 0.5, 0.01); 
			}
/*
			if (total_violation == 0) {
				phi = max(1.0, phi - 1);  			
			} else {
				phi += 1;  							
			}
*/
        }
        
        if (non_improve_count > 0 && non_improve_count % T == 0) {
        	if (non_improve_count >= 4 * T){
        		perturbation(Lmax);
            	non_improve_count = 0;
			}else{
				perturbation(L0);
			}
        }
    }
    
    Individual result;
    result.assignment = best_feasible_assignment;
    result.profit = best_feasible_profit;
    return result;
}



bool checkAddForChild(int task_idx, int r_idx, const vector<vector<int>>& resource_usage_child, const vector<vector<int>>& resource_power_usage_child) {
    const auto& task = tasks[task_idx];
    
    for (int k = task.first_event; k <= task.last_event; ++k) {
        legacy_batch::check_deadline();
        if (resource_usage_child[r_idx][k] + task.usage > capacity) {
        	return false;
		}
        if (resource_power_usage_child[r_idx][k] + task.power > power_capacity) {
            return false;
        }
    }
    return true;
}


void applyAddForChild(int task_idx, int r_idx, vector<vector<int>>& resource_usage_child, vector<vector<int>>& resource_power_usage_child) {
    const auto& task = tasks[task_idx];
    
    for (int k = task.first_event; k <= task.last_event; ++k) {
        legacy_batch::check_deadline();
        resource_usage_child[r_idx][k] += task.usage;
        resource_power_usage_child[r_idx][k] += task.power; 
    }
}



Individual GPX_crossover(const Individual& parent1, const Individual& parent2) {
	Individual child(num_tasks);
	vector<bool> assigned(num_tasks, false);
	vector<vector<int>> resource_usage_child(num_resources, vector<int>(event_points.size(), 0));
    vector<vector<int>> resource_power_usage_child(num_resources, vector<int>(event_points.size(), 0)); 
	
	vector<set<int>> classes1(num_resources);
	vector<set<int>> classes2(num_resources);
	for (int t = 0; t < num_tasks; t++) {
        legacy_batch::check_deadline();
		if (parent1.assignment[t] != -1) {
			classes1[parent1.assignment[t]].insert(t);
		}
		if (parent2.assignment[t] != -1) {
			classes2[parent2.assignment[t]].insert(t);
		}
	}
    
	vector<set<int>> classes1_copy = classes1;
	vector<set<int>> classes2_copy = classes2;
    
	for (int l = 0; l < num_resources; l++) {
        legacy_batch::check_deadline();
		vector<set<int>>& current_classes = (l % 2 == 0) ? classes1_copy : classes2_copy;
	
		int max_size = -1;
		int selected_r = -1;
		for (int r = 0; r < num_resources; r++) {
        legacy_batch::check_deadline();
			if (static_cast<int>(current_classes[r].size()) > max_size) {
				max_size = current_classes[r].size();
				selected_r = r;
			}
		}
		
		if (selected_r == -1) continue;
		
		set<int> selected_tasks = current_classes[selected_r];
        
		for (int task_id : selected_tasks) {
        legacy_batch::check_deadline();
			if (assigned[task_id]) continue; 
	
			if (checkAddForChild(task_id, selected_r, resource_usage_child, resource_power_usage_child)) {
				applyAddForChild(task_id, selected_r, resource_usage_child, resource_power_usage_child);
				child.assignment[task_id] = selected_r;
				assigned[task_id] = true;
				child.profit += tasks[task_id].profit;
				best_solution_timing::observe(child.profit, child.assignment);
			}
		}
        
		for (int r = 0; r < num_resources; r++) {
        legacy_batch::check_deadline();
			for (int task_id : selected_tasks) {
        legacy_batch::check_deadline();
				classes1_copy[r].erase(task_id);
				classes2_copy[r].erase(task_id);
			}
		}
	}
    
	vector<int> unassigned;
	for (int t = 0; t < num_tasks; t++) {
        legacy_batch::check_deadline();
		if (!assigned[t]) {
			unassigned.push_back(t);
		}
	}
	
	sort(unassigned.begin(), unassigned.end(), [&](int a, int b) {
		return tasks[a].profit > tasks[b].profit;
	});
	
	
	for (int task_id : unassigned) {
        legacy_batch::check_deadline();
		for (int r : tasks[task_id].resources) {
        legacy_batch::check_deadline();
			if (checkAddForChild(task_id, r, resource_usage_child, resource_power_usage_child)) {
				applyAddForChild(task_id, r, resource_usage_child, resource_power_usage_child);
				child.assignment[task_id] = r;
				child.profit += tasks[task_id].profit;
				best_solution_timing::observe(child.profit, child.assignment);
				assigned[task_id] = true;
				break;
			}
		}
	}
	
    
	return child;
}



Individual backbone_crossover(const Individual& parent1, const Individual& parent2) {
	Individual child(num_tasks);
	vector<bool> assigned(num_tasks, false); 
	vector<vector<int>> resource_usage_child(num_resources, vector<int>(event_points.size(), 0));
    vector<vector<int>> resource_power_usage_child(num_resources, vector<int>(event_points.size(), 0)); 
	
	vector<vector<int>> groups1(num_resources);
	vector<vector<int>> groups2(num_resources);
	for (int t = 0; t < num_tasks; t++) {
        legacy_batch::check_deadline();
		if (parent1.assignment[t] != -1) {
			groups1[parent1.assignment[t]].push_back(t);
		}
		if (parent2.assignment[t] != -1) {
			groups2[parent2.assignment[t]].push_back(t);
		}
	}
    
	vector<vector<int>> weights(num_resources, vector<int>(num_resources, 0));
	for (int i = 0; i < num_resources; i++) {
        legacy_batch::check_deadline();
		for (int j = 0; j < num_resources; j++) {
        legacy_batch::check_deadline();
			for (int task_id : groups1[i]) {
        legacy_batch::check_deadline();
				if (find(groups2[j].begin(), groups2[j].end(), task_id) != groups2[j].end()) {
					weights[i][j]++;
				}
			}
		}
	}

	vector<int> match1(num_resources, -1); 
	vector<int> match2(num_resources, -1); 
	vector<pair<int, pair<int, int>>> edges;
	for (int i = 0; i < num_resources; i++) {
        legacy_batch::check_deadline();
		for (int j = 0; j < num_resources; j++) {
        legacy_batch::check_deadline();
			if (weights[i][j] > 0) {
				edges.push_back({weights[i][j], {i, j}});
			}
		}
	}
	sort(edges.begin(), edges.end(), greater<pair<int, pair<int, int>>>());
	
	for (const auto& edge : edges) {
        legacy_batch::check_deadline();
		int i = edge.second.first;
		int j = edge.second.second;
		if (match1[i] == -1 && match2[j] == -1) {
			match1[i] = j;
			match2[j] = i;
		}
	}
	
	vector<vector<int>> unique_tasks1(num_resources);
	vector<vector<int>> unique_tasks2(num_resources);
	
	for (int i = 0; i < num_resources; i++) {
        legacy_batch::check_deadline();
		if (match1[i] == -1) continue;
		
		int j = match1[i];
		vector<int> common_tasks;
		
		for (int task_id : groups1[i]) {
        legacy_batch::check_deadline();
			auto it = find(groups2[j].begin(), groups2[j].end(), task_id);
			if (it != groups2[j].end()) {
				common_tasks.push_back(task_id);
			} else {
				unique_tasks1[i].push_back(task_id);
			}
		}
	
		for (int task_id : groups2[j]) {
        legacy_batch::check_deadline();
			if (find(groups1[i].begin(), groups1[i].end(), task_id) == groups1[i].end()) {
				unique_tasks2[j].push_back(task_id);
			}
		}
	
		for (int task_id : common_tasks) {
        legacy_batch::check_deadline();
			if (checkAddForChild(task_id, i, resource_usage_child, resource_power_usage_child)) {
				applyAddForChild(task_id, i, resource_usage_child, resource_power_usage_child);
				child.assignment[task_id] = i;
				assigned[task_id] = true;
				child.profit += tasks[task_id].profit;
				best_solution_timing::observe(child.profit, child.assignment);
			}
		}
		
		sort(unique_tasks1[i].begin(), unique_tasks1[i].end(), [&](int a, int b) {
			return tasks[a].profit > tasks[b].profit;
		});
	
		sort(unique_tasks2[j].begin(), unique_tasks2[j].end(), [&](int a, int b) {
			return tasks[a].profit > tasks[b].profit;
		});
	}
	
	for (int i = 0; i < num_resources; i++) {
        legacy_batch::check_deadline();
		int idx1 = 0, idx2 = 0;
		while (idx1 < unique_tasks1[i].size() || idx2 < unique_tasks2[i].size()) {
        legacy_batch::check_deadline();
			if (idx1 < unique_tasks1[i].size()) {
				int task_id = unique_tasks1[i][idx1++];
				if (!assigned[task_id] && checkAddForChild(task_id, i, resource_usage_child, resource_power_usage_child)) {
					applyAddForChild(task_id, i, resource_usage_child, resource_power_usage_child);
					child.assignment[task_id] = i;
					assigned[task_id] = true;
					child.profit += tasks[task_id].profit;
					best_solution_timing::observe(child.profit, child.assignment);
				}
			}
	
			if (idx2 < unique_tasks2[i].size()) {
				int task_id = unique_tasks2[i][idx2++];
				if (!assigned[task_id] && checkAddForChild(task_id, i, resource_usage_child, resource_power_usage_child)) {
					applyAddForChild(task_id, i, resource_usage_child, resource_power_usage_child);
					child.assignment[task_id] = i;
					assigned[task_id] = true;
					child.profit += tasks[task_id].profit;
					best_solution_timing::observe(child.profit, child.assignment);
				}
			}
		}
	}
    
	vector<int> unassigned;
	for (int t = 0; t < num_tasks; t++) {
        legacy_batch::check_deadline();
		if (!assigned[t]) {
			unassigned.push_back(t);
		}
	}
	
	sort(unassigned.begin(), unassigned.end(), [&](int a, int b) {
		return tasks[a].profit > tasks[b].profit;
	});
	
	for (int task_id : unassigned) {
        legacy_batch::check_deadline();
		for (int r : tasks[task_id].resources) {
        legacy_batch::check_deadline();
			if (checkAddForChild(task_id, r, resource_usage_child, resource_power_usage_child)) {
				applyAddForChild(task_id, r, resource_usage_child, resource_power_usage_child);
				child.assignment[task_id] = r;
				child.profit += tasks[task_id].profit;
				best_solution_timing::observe(child.profit, child.assignment);
				break;
			}
		}
	}
	
	return child;
}


pair<Individual, string> choose_crossover(const Individual& parent1, const Individual& parent2) {
    double rand_val = static_cast<double>(rand()) / RAND_MAX;
    
	if (rand_val < gpx_prob) {
        return {GPX_crossover(parent1, parent2), "GPX"};
    } else {
        return {backbone_crossover(parent1, parent2), "Backbone"};
    }
    
}


void update_crossover_probabilities(const string& crossover_type) {
    if (crossover_type == "GPX") {
		q1++;
	} else {
		q2++;
	}
	
    gpx_prob = (50.0 + q1) / (100.0 + q1 + q2);
    backbone_prob = 1.0 - gpx_prob;
}



void initializePopulation() {
    population.clear();
    best_individual_index = -1;
    int best_profit = -1;

    for (int i = 0; i < POP_SIZE; ++i) {
        legacy_batch::check_deadline();
        Individual ind;
        greedyInitialization(ind.assignment, ind.profit);
        
        cout << "Initializing individual " << i << ", greedy profit: " << ind.profit << endl;

        Individual optimized_ind = tabuSearch(ind, 20000, 2500);
        population.push_back(optimized_ind);
        
        cout << "--> Optimized profit: " << optimized_ind.profit << endl;

        if (optimized_ind.profit > best_profit) {
            best_profit = optimized_ind.profit;
            best_individual_index = i;
        }
    }
}


pair<int, int> select_parents() {
    uniform_int_distribution<> dist(0, POP_SIZE - 1);
    int p1 = dist(rng);
    int p2;
    do { 
		p2 = dist(rng); 
	} while (p1 == p2);
    return {p1, p2};
}



void updatePopulation(const Individual& child, const string& crossover_type) {
	int worst_index = 0;
	for (int i = 1; i < POP_SIZE; i++) {
        legacy_batch::check_deadline();
		if (population[i].profit < population[worst_index].profit) {
			worst_index = i;
		}
	}
	
	if (child.profit > population[worst_index].profit) {
		population[worst_index] = child;
		cout << "Replaced individual " << worst_index << " with child profit: " << child.profit << endl;
	
		update_crossover_probabilities(crossover_type);
		
		if (child.profit > population[best_individual_index].profit) {
			best_individual_index = worst_index;
		}
	}
}




// Check the actual retained assignment before reporting any run as feasible.
void validateFinalAssignment(const vector<int>& assignment, int reported_profit) {
    if (assignment.size() != tasks.size()) throw runtime_error("Assignment size mismatch.");
    vector<map<int, pair<long long, long long>>> changes(num_resources);
    long long profit = 0;
    for (size_t i = 0; i < tasks.size(); ++i) {
        const int resource = assignment[i];
        if (resource == -1) continue;
        const Task& task = tasks[i];
        if (resource < 0 || resource >= num_resources ||
            find(task.resources.begin(), task.resources.end(), resource) == task.resources.end())
            throw runtime_error("Retained assignment uses an ineligible resource.");
        profit += task.profit;
        changes[resource][task.start].first += task.usage;
        changes[resource][task.start].second += task.power;
        changes[resource][task.end].first -= task.usage;
        changes[resource][task.end].second -= task.power;
    }
    if (profit != reported_profit) throw runtime_error("Retained assignment profit mismatch.");
    for (const auto& resource_changes : changes) {
        long long bandwidth = 0, power = 0;
        for (const auto& event : resource_changes) {
            bandwidth += event.second.first;
            power += event.second.second;
            if (bandwidth < 0 || power < 0 || bandwidth > capacity || power > power_capacity)
                throw runtime_error("Retained assignment violates a resource capacity.");
        }
    }
}


// Standalone settings for a single instance. No manifest is needed.
namespace single_case {
struct Settings {
    int bandwidth, power;
    std::uint32_t seed;
};

inline Settings resolve(const std::string& path, int bandwidth, int power,
                        std::optional<std::uint32_t> first_seed) {
    if (path.empty()) throw std::runtime_error("Set input_file in main().");
    const std::string file = path.substr(path.find_last_of("/\\") + 1);
    const std::string stem = file.substr(0, file.find_last_of('.'));
    const auto pos = stem.rfind('_');
    const std::string group = pos == std::string::npos ? "" : stem.substr(pos + 1);
    struct Limits { const char* group; int bandwidth, power; };
    static constexpr Limits sets[] = {
        {"I", 10, 100}, {"II", 10, 10}, {"III", 5, 5},
        {"IV", 5, 100}, {"V", 10, 100}, {"VI", 10, 100}
    };
    for (const auto& s : sets) {
        if (group != s.group) continue;
        if ((bandwidth != 0 && bandwidth != s.bandwidth) ||
            (power != 0 && power != s.power))
            throw std::runtime_error("Capacity settings conflict with Set " + group);
        bandwidth = s.bandwidth;
        power = s.power;
        break;
    }
    if (bandwidth <= 0 || power <= 0)
        throw std::runtime_error("Supply positive bandwidth_mhz and power_w for custom inputs.");

    // First seed recorded for each benchmark. Each run advances the seed by one.
    struct Entry { const char* name; std::uint32_t seed; };
    static constexpr Entry seeds[] = {
        {"t50_b10_I", 20261017u}, {"t100_b10_I", 20262017u}, {"t100_b20_I", 20263017u},
        {"t200_b50_I", 20264017u}, {"t500_b50_I", 20265017u}, {"t500_b100_I", 20266017u},
        {"t800_b100_I", 21267017u}, {"t1000_b50_I", 20268017u}, {"t1000_b150_I", 20269017u},
        {"t1000_b200_I", 20270017u}, {"t1500_b200_I", 20271017u}, {"t2000_b50_I", 20272017u},
        {"t2000_b200_I", 20273017u}, {"t2000_b300_I", 20274017u}, {"t2500_b300_I", 20275017u},
        {"t3000_b200_I", 21276017u}, {"t3000_b300_I", 21277017u}, {"t4000_b300_I", 20278017u},
        {"t5000_b150_I", 20279017u}, {"t5000_b200_I", 20280017u}, {"t5000_b300_I", 20281017u},
        {"t5000_b1000_I", 20282017u}, {"t6000_b150_I", 21283017u}, {"t6000_b200_I", 21284017u},
        {"t6000_b300_I", 20285017u}, {"t8000_b150_I", 20286017u}, {"t8000_b200_I", 20287017u},
        {"t8000_b300_I", 21288017u}, {"t10000_b200_I", 20289017u}, {"t10000_b300_I", 21290017u},
        {"t50_b10_II", 20291017u}, {"t100_b10_II", 20292017u}, {"t100_b20_II", 20293017u},
        {"t200_b50_II", 20294017u}, {"t500_b50_II", 20295017u}, {"t500_b100_II", 20296017u},
        {"t800_b100_II", 21297017u}, {"t1000_b50_II", 20298017u}, {"t1000_b150_II", 20299017u},
        {"t1000_b200_II", 20300017u}, {"t1500_b200_II", 21301017u}, {"t2000_b50_II", 20302017u},
        {"t2000_b200_II", 21303017u}, {"t2000_b300_II", 21304017u}, {"t2500_b300_II", 21305017u},
        {"t3000_b200_II", 20306017u}, {"t3000_b300_II", 20307017u}, {"t4000_b300_II", 20308017u},
        {"t5000_b150_II", 21309017u}, {"t5000_b200_II", 21310017u}, {"t5000_b300_II", 20311017u},
        {"t5000_b1000_II", 20312017u}, {"t6000_b150_II", 20313017u}, {"t6000_b200_II", 21314017u},
        {"t6000_b300_II", 20315017u}, {"t8000_b150_II", 20316017u}, {"t8000_b200_II", 21317017u},
        {"t8000_b300_II", 21318017u}, {"t10000_b200_II", 20319017u}, {"t10000_b300_II", 20320017u},
        {"t50_b10_III", 20321017u}, {"t100_b10_III", 20322017u}, {"t100_b20_III", 20323017u},
        {"t200_b50_III", 20324017u}, {"t500_b50_III", 20325017u}, {"t500_b100_III", 20326017u},
        {"t800_b100_III", 20327017u}, {"t1000_b50_III", 20328017u}, {"t1000_b150_III", 20329017u},
        {"t1000_b200_III", 21330017u}, {"t1500_b200_III", 20331017u}, {"t2000_b50_III", 21332017u},
        {"t2000_b200_III", 20333017u}, {"t2000_b300_III", 20334017u}, {"t2500_b300_III", 20335017u},
        {"t3000_b200_III", 21336017u}, {"t3000_b300_III", 21337017u}, {"t4000_b300_III", 20338017u},
        {"t5000_b150_III", 21339017u}, {"t5000_b200_III", 20340017u}, {"t5000_b300_III", 21341017u},
        {"t5000_b1000_III", 20342017u}, {"t6000_b150_III", 20343017u}, {"t6000_b200_III", 20344017u},
        {"t6000_b300_III", 20345017u}, {"t8000_b150_III", 20346017u}, {"t8000_b200_III", 21347017u},
        {"t8000_b300_III", 20348017u}, {"t10000_b200_III", 20349017u}, {"t10000_b300_III", 21350017u},
        {"t50_b10_IV", 20351017u}, {"t100_b20_IV", 20352017u}, {"t200_b50_IV", 20353017u},
        {"t500_b100_IV", 20354017u}, {"t1000_b100_IV", 20355017u}, {"t3000_b200_IV", 20356017u},
        {"t5000_b200_IV", 20357017u}, {"t6000_b150_IV", 20358017u}, {"t8000_b150_IV", 20359017u},
        {"t10000_b200_IV", 20360017u}, {"t50_b10_V", 20361017u}, {"t100_b20_V", 20362017u},
        {"t200_b50_V", 20363017u}, {"t500_b100_V", 20364017u}, {"t1000_b200_V", 20365017u},
        {"t3000_b300_V", 20366017u}, {"t5000_b200_V", 21367017u}, {"t6000_b200_V", 21368017u},
        {"t8000_b200_V", 21369017u}, {"t10000_b200_V", 20370017u}, {"t100000_b50_VI", 20371017u},
        {"t100000_b100_VI", 20372017u}, {"t100000_b200_VI", 21373017u}, {"t100000_b500_VI", 21374017u},
        {"t100000_b1000_VI", 21375017u}, {"t200000_b50_VI", 20376017u}, {"t200000_b100_VI", 21377017u},
        {"t200000_b200_VI", 20378017u}, {"t200000_b500_VI", 20379017u}, {"t200000_b1000_VI", 20380017u},
    };
    if (!first_seed) {
        for (const auto& e : seeds) {
            if (stem == e.name) { first_seed = e.seed; break; }
        }
    }
    return {bandwidth, power, first_seed.value_or(seeds[0].seed)};
}
} // namespace single_case

int main(int argc, char** argv) {
    // ---- Edit here, rebuild and run without arguments. ----
    const std::string input_file = "t50_b10_I.txt";  // Relative to the working directory, or an absolute path.
    const std::string output_file = "";              // Empty: use the standard report name.
    const int bandwidth_mhz = 0;                     // 0: infer from the set suffix.
    const int power_w = 0;                           // 0: infer from the set suffix.
    const std::optional<std::uint32_t> first_seed = std::nullopt;  // Archived seed, or set e.g. 20261017u.
    // Ten independent runs. Each gets 2400 s below 5000 tasks, otherwise 4800 s.
    // Stop at 100 generations or the time limit, whichever comes first.
    // ------------------------------------------------------
    try {
        legacy_batch::Options options;
        if (argc == 1 || (argc == 2 && argv[1][0] != '-')) {
            options.input = argc == 1 ? input_file : argv[1];
            options.output = output_file;
            const auto settings = single_case::resolve(options.input, bandwidth_mhz, power_w, first_seed);
            options.capacity = settings.bandwidth;
            options.power_capacity = settings.power;
            options.seed = settings.seed;
        } else {
            // The original explicit single-instance arguments remain available.
            options = legacy_batch::parse(argc, argv);
        }
        if (options.runs != 10) throw std::runtime_error("This build requires 10 runs per instance.");
        if (options.help) {
            cout << "Without arguments: use the settings in main().\n"
                 << "Worker: HEA.exe input.txt --output result.txt --runs 10 "
                    "--seed 20261017 --time-limit 2400 --iterations 100 "
                    "--capacity 10 --power-capacity 100\n";
            return 0;
        }
        capacity = options.capacity;
        power_capacity = options.power_capacity;
        readInputFile(options.input);
        if (num_tasks <= 0 || num_resources <= 0) throw runtime_error("Input has no valid tasks or resources.");
        discretizeTimePoints();
        const double run_limit = options.time_limit > 0.0 ? options.time_limit :
            (num_tasks < 5000 ? 2400.0 : 4800.0);
        if (options.output.empty()) {
            const size_t slash = options.input.find_last_of("/\\");
            string filename = options.input.substr(slash == string::npos ? 0 : slash + 1);
            const size_t dot = filename.find_last_of('.');
            options.output = filename.substr(0, dot) + "_HEA_result.txt";
        }
        ofstream outfile(options.output);
        if (!outfile) throw runtime_error("Cannot open output file: " + options.output);
        outfile << setprecision(12);
        cout << setprecision(12);
        outfile << "Algorithm: HEA\nInput: " << options.input
                << "\nTasks: " << num_tasks << "\nResources: " << num_resources
                << "\nCapacity: " << capacity << "\nPower capacity: " << power_capacity
                << "\nRun time limit: " << run_limit << " seconds\n"
                << "Time to best convention: first strict improvement to the final retained feasible profit.\n";
        vector<int> all_profits;
        vector<double> all_times, all_ttbs;
        for (int run = 1; run <= options.runs; ++run) {
            const auto start_time_run = legacy_batch::Clock::now();
            best_solution_timing::reset(start_time_run, num_tasks);
            legacy_batch::start_deadline(start_time_run, run_limit);
            const uint32_t run_seed = options.seed + static_cast<uint32_t>(run - 1);
            rng.seed(run_seed);
            srand(run_seed); // The original crossover selector also uses C rand().
            population.clear();
            best_individual_index = -1;
            gpx_prob = 0.5;
            backbone_prob = 0.5;
            q1 = 0;
            q2 = 0;
            int completed_iterations = 0;
            bool initialization_completed = false;
            bool timed_out = false;
            cout << "Run " << run << '/' << options.runs << " started (seed " << run_seed << ").\n";
            try {
                legacy_batch::require_time();
                initializePopulation();
                initialization_completed = true;
                for (int gen = 0; gen < options.iterations; ++gen) {
                    legacy_batch::require_time();
                    const auto parents = select_parents();
                    const auto crossover = choose_crossover(population[parents.first], population[parents.second]);
                    Individual improved = tabuSearch(crossover.first, 20000, 2500);
                    updatePopulation(improved, crossover.second);
                    completed_iterations = gen + 1;
                    cout << "Generation " << completed_iterations << '/' << options.iterations
                         << ", best profit " << best_solution_timing::bestProfit() << '\n';
                }
            } catch (const legacy_batch::DeadlineReached&) {
                timed_out = true;
            }
            // The retained best is valid even if initialization or a TS move was interrupted.
            const double seconds_run = chrono::duration<double>(legacy_batch::Clock::now() - start_time_run).count();
            legacy_batch::stop_deadline();
            const int best_profit = best_solution_timing::bestProfit();
            const vector<int>& assignment = best_solution_timing::state().best_assignment;
            const double ttb = best_solution_timing::seconds();
            validateFinalAssignment(assignment, best_profit);
            if (ttb < 0.0 || ttb > seconds_run || (best_profit == 0 && ttb != 0.0))
                throw runtime_error("Time-to-best is inconsistent with the final retained solution.");
            all_profits.push_back(best_profit);
            all_times.push_back(seconds_run);
            all_ttbs.push_back(ttb);
            const string status = timed_out ? "TIME_LIMIT" : "COMPLETE";
            const string reason = timed_out ? (initialization_completed ? "run_deadline" : "run_deadline_during_initialization") : "iteration_limit";
            cout << "Run " << run << " Final Best Profit: " << best_profit
                 << ", time " << seconds_run << ", time to best " << ttb << ", " << status << '\n';
            outfile << "==============================================\n"
                    << "Run " << run << " Final Best Profit: " << best_profit << '\n'
                    << "Time for this run: " << seconds_run << " seconds.\n"
                    << "Time to best solution: " << ttb << " seconds.\n"
                    << "Run seed: " << run_seed << '\n'
                    << "Run status: " << status << '\n'
                    << "Completed iterations: " << completed_iterations << '\n'
                    << "Solver calls: 0\n"
                    << "Stop reason: " << reason << '\n'
                    << "Feasibility check: PASS\n"
                    << "--- Assignment Details ---\n";
            for (int i = 0; i < num_tasks; ++i) {
                if (assignment[i] != -1)
                    outfile << " Task " << tasks[i].id << " assigned to resource " << assignment[i] + 1
                            << " (profit: " << tasks[i].profit << ")\n";
            }
            outfile.flush();
        }
        legacy_batch::write_summary(outfile, all_profits, all_times, all_ttbs);
        legacy_batch::write_summary(cout, all_profits, all_times, all_ttbs);
        if (!outfile) throw runtime_error("Error writing result file.");
        return 0;
    } catch (const exception& error) {
        cerr << "Error: " << error.what() << '\n';
        return 1;
    }
}
