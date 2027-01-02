# dup and clone of a MatchData, with the copy hooks of the program.
def show(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end

M = "xaby".match(/(a)(?<n>b)?/)
%i[dup clone].each do |name|
  c = M.send(name)
  show(name) { [c, c == M, c.equal?(M), c.class, c.to_a, c[:n], c.begin(0), c.pre_match, c.post_match, c.regexp] }
  show("#{name} frozen") { [c.frozen?, M.dup.freeze.send(name).frozen?] }
  show("#{name} respond_to?") { M.respond_to?(name) }
end
show("freeze: true") { M.clone(freeze: true).frozen? }
show("freeze: false") { M.dup.freeze.clone(freeze: false).frozen? }
show("freeze: 1") { M.clone(freeze: 1) }
show("dup(1)") { M.dup(1) }
show("map") { [M, 1, nil].map(&:dup) }

one = "xa".match(/a/)
def one.name = :one
show("clone of a singleton method") { one.clone.name }
show("dup of a singleton method") { one.dup.name }

"other".match(/t/)
M.dup
show("last match") { $~ }

class MatchData
  def initialize_dup(other) = (super; puts "initialize_dup #{other.to_a}")
  def initialize_clone(other, freeze: nil) = (super; puts "initialize_clone #{freeze.inspect}")
end
show("initialize_dup") { M.dup }
show("initialize_clone") { M.clone(freeze: true) }
show("initialize_copy of a String") { M.dup.send(:initialize_copy, "a") }
show("initialize_copy of a frozen one") { M.dup.freeze.send(:initialize_copy, M) }

module Lead
  def initialize_copy(other) = (puts "initialize_copy"; super)
end
MatchData.prepend(Lead)
show("initialize_copy") { [M.dup, M.clone] }

# an undefined hook is sent, and raises or reaches method_missing
def try(label) = show(label) { yield.class }
Lead.send(:remove_method, :initialize_copy)
class MatchData
  remove_method :initialize_dup, :initialize_clone
  undef_method :initialize_copy
end
try("no initialize_copy, dup") { M.dup }
try("no initialize_copy, clone") { M.clone }
class MatchData
  def initialize_dup(other) = puts("own initialize_dup")
  undef_method :initialize_clone
end
try("own initialize_dup") { M.dup }
try("no initialize_clone") { M.clone }
try("no initialize_clone, freeze: true") { M.clone(freeze: true) }
class MatchData
  def method_missing(name, *args) = puts("missing #{name} #{args.size}")
end
try("method_missing") { M.clone }
try("method_missing, freeze: false") { M.clone(freeze: false) }
