def read_first = $first
def write_first(v) = $first = v
def read_last = $last

p read_first
write_first(1)
p read_first
write_first([2])
p read_first
$second = 3
$last = 4
p read_last
alias $first $second
p read_first, read_last
write_first(5)
p $second, read_first, read_last
alias $first $last
p read_first
write_first(6)
p $second, read_first, read_last

def current_error = $!
def current_match = $~
def verbose = $VERBOSE
p current_error, current_match, verbose
begin
  raise "caught"
rescue
  p current_error.message
end
p current_error
$VERBOSE = nil
p verbose
