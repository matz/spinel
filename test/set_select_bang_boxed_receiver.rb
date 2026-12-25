# keep_if and select! on a value that may be an Array or a Set.
require "set"

def select_in(i)
  xs = [[1, 2, 3], Set[1, 2]][i].dup
  xs.select! { |x| x > 1 }
  p xs
end

def keep_in(i)
  xs = [[1, 2, 3], Set[1, 2]][i].dup
  p xs.keep_if { |x| x > 1 }
end

select_in(0)
select_in(1)
keep_in(0)
keep_in(1)
