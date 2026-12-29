# x.m(*a) where m is a builtin's name with one count and a class of the program
# defines it with a rest and keywords, or with optional parameters: the method
# gets the elements there are, no nil for a missing one and none dropped.
class Src
  def include?(*a, **k) = [:include?, a, k]
  def index(*a, **k) = [:index, a, k]
  def key?(*a, **k) = [:key?, a, k]
  def start_with?(*a, **k) = [:start_with?, a, k]
  def join(*a, **k) = [:join, a, k]
  def delete(*a, **k) = [:delete, a, k]
  def fetch(*a, **k) = [:fetch, a, k]
end

class Opt
  def member?(a = :none, b = :none, **k) = [:member?, a, b, k]
  def count(a = :none, b = :none, **k) = [:count, a, b, k]
end

def try
  p yield
rescue NoMethodError, ArgumentError, TypeError, IndexError => e
  puts "#{e.class}: #{e.message}"
end

def do_include(x, *a) = x.include?(*a)
def do_index(x, *a) = x.index(*a)
def do_key(x, *a) = x.key?(*a)
def do_start(x, *a) = x.start_with?(*a)
def do_join(x, *a) = x.join(*a)
def do_delete(x, *a) = x.delete(*a)
def do_fetch(x, *a) = x.fetch(*a)
def do_member(x, *a) = x.member?(*a)
def do_count(x, *a) = x.count(*a)

LISTS = [[], [1], [1, 2], [1, 2, 3]]

[Src.new, 3].each do |x|
  LISTS.each do |a|
    try { do_include(x, *a) }
    try { do_index(x, *a) }
    try { do_key(x, *a) }
    try { do_start(x, *a) }
    try { do_join(x, *a) }
    try { do_delete(x, *a) }
    try { do_fetch(x, *a) }
  end
end

[Opt.new, 3].each do |x|
  LISTS.first(3).each do |a|
    try { do_member(x, *a) }
    try { do_count(x, *a) }
  end
end

# a builtin value answers for its own count
[Src.new, [1, 2], [1, 2].each].each do |x|
  try { do_include(x, 1) }
  try { do_include(x) }
  try { do_include(x, 1, 2) }
  try { do_index(x, 2) }
end
[Src.new, { 1 => 2 }].each do |x|
  try { do_key(x, 1) }
  try { do_fetch(x, 1) }
  try { do_fetch(x, 5, :other) }
end

# a receiver no class of the program can be
def in_array(*a) = [1, 2].include?(*a)
def in_string(*a) = "ab".start_with?(*a)
p in_array(1), in_string("a")

# with keywords after the splat
def do_include_kw(x, *a) = x.include?(*a, k: 1)
def do_index_kw(x, *a) = x.index(*a, k: 1)
[Src.new, 3].each do |x|
  try { do_include_kw(x) }
  try { do_include_kw(x, 1) }
  try { do_include_kw(x, 1, 2) }
  try { do_index_kw(x) }
  try { do_index_kw(x, 1, 2) }
end

# a keyword is no positional, a required one either
class Need
  def include?(need:, **k) = [:include?, need, k]
  def index(a, need:, **k) = [:index, a, need, k]
end
def do_include_need(x, *a) = x.include?(*a, need: 1)
def do_index_need(x, *a) = x.index(*a, need: 1)
[Need.new, 3].each do |x|
  try { do_include_need(x) }
  try { do_index_need(x, 1) }
end
try { do_include_need(Need.new, 1) }
try { do_index_need(Need.new) }

# a block goes to the method for every count
class Blk
  def delete(*a, **k, &b) = [:delete, a, b ? b.call : :none]
  def include?(*a, **k, &b) = [:include?, a, b ? b.call : :none]
end
class BlkRest
  def delete(*a, &b) = [:delete, a, b ? b.call : :none]
end
def do_delete_block(x, *a, &b) = x.delete(*a, &b)
def do_include_block(x, *a, &b) = x.include?(*a, &b)
def do_delete_literal(x, *a) = x.delete(*a) { :literal }
[Blk.new, BlkRest.new].each do |x|
  LISTS.each do |a|
    p do_delete_block(x, *a) { :given }, do_delete_block(x, *a), do_delete_literal(x, *a)
  end
end
LISTS.each { |a| p do_include_block(Blk.new, *a) { :given } }
p do_delete_block([1, 2], 5) { :given }, do_delete_block([1, 2], 1) { :given }
