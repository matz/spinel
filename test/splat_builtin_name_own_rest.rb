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
