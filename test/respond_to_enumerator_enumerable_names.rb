e = [1, 2].each
p %i[filter_map tally min_by each_entry lazy to_set chain].map { |n| e.respond_to?(n) }
p %i[filter_map tally min_by each_entry lazy to_set chain].map { |n| [e, (1..2)].last.respond_to?(n) }
