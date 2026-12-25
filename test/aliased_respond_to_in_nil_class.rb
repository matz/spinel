# A program that keeps NilClass's and MatchData's own respond_to? by alias
# runs.
class NilClass
  alias rt0 respond_to?
  def respond_to?(n, all = false) = n == :zz || rt0(n, all)
end
class MatchData
  alias_method :rt1, :respond_to?
  def respond_to?(n, all = false) = n == :zz || rt1(n, all)
end
x = ARGV.empty? ? nil : [1]
p x.respond_to?(:to_a)
h = { a: 1 }
p h[:b].respond_to?(:to_a)
y = ["a".match(/a/), 1][ARGV.size]
p y.respond_to?(:captures)
