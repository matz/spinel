# A block that reads an outer variable, given to fetch on a value that may
# be a Hash or an object of a class whose fetch takes no block: the arm
# that ignores the block needs none, and the Hash's runs it with its
# captures (options.fetch(:escape) { options.fetch(:escape_html, false) }).
class S
  def fetch(k) = k
end
class Ctx
  def initialize = @h = { escape: nil }
  def fetch(key, *default) = @h.fetch(key, *default)
end
def pick0(o) = o.fetch(:a) { o.fetch(:b) }
def pick(o) = o.fetch(:a) { o }
def pick2(o) = o.fetch(:a) { o.size }
def pick3(o) = (q = 5; o.fetch(:a) { q })
def esc(options) = options.fetch(:escape) { options.fetch(:escape_html, false) }
p pick0([{a: 1}, S.new][ARGV.size]), pick0([S.new, {a: 1}][ARGV.size])
p pick([{}, S.new][ARGV.size]).class
p pick2([{}, S.new][ARGV.size])
p pick3([{}, S.new][ARGV.size]), pick3([S.new, {}][ARGV.size])
p esc({ escape_html: true }), esc({ escape: 1 }), esc([Ctx.new, {}][ARGV.size])
o = [{ b: 2 }, S.new][ARGV.size]
p o.fetch(:a) { |k| [k, o.fetch(:b)] }
