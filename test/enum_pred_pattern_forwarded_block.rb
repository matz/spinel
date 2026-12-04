# any?/all?/one?/none? with a pattern test the pattern and leave the block
# unused, a forwarded `&b` included, on a receiver a program class shares.
class Picky
  def none?(*) = :picky
end

def none_of(v, a, &b) = v.none?(a, &b)
def preds(v, a, &b) = [v.any?(a, &b), v.all?(a, &b), v.one?(a, &b), v.none?(a, &b)]

v = [{ a: 1 }, Picky.new][ARGV.size]
p none_of(v, Array)
p none_of(v, Array) { |x| true }
p none_of(v, Integer)

w = [[1, :a], Picky.new][ARGV.size]
p preds(w, Integer)
p preds(w, Integer) { |x| true }
