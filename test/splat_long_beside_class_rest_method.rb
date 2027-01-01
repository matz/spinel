# A splat longer than any builtin's counts, beside a class's own method of
# the name that takes a rest: the class has the list whole, a builtin with
# an upper bound raises with its counts, and one without takes them all.
class Own
  def self.sub(*a) = [:sub, a]
  def self.round(*a) = [:round, a]
  def self.push(*a) = [:push, a]
  def self.values_at(*a) = [:values_at, a]
end

def sub_of(x, *a) = x.sub(*a)
def round_of(x, *a) = x.round(*a)
def push_of(x, *a) = x.push(*a)
def values_of(x, *a) = x.values_at(*a)

def try
  p yield
rescue ArgumentError, NoMethodError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

long = (1..12).to_a
[Own, "abc", nil].each do |x|
  try { sub_of(x, "b", "x") }
  try { sub_of(x, *long) }
end
[Own, 3.75, nil].each do |x|
  try { round_of(x) }
  try { round_of(x, 1) }
  try { round_of(x, *long) }
end
[Own, [3, 4], nil].each do |x|
  try { push_of(x, 1) }
  try { push_of(x, *long) }
  try { values_of(x, 0, 1) }
  try { values_of(x, *long) }
end
