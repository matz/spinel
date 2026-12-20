# A store into a local holding a Hash nested in another, where the local
# is written by a program method's answer (`def get(k) = @hash[k]`), a
# `[]` of the program's, a copy of one, or `x || {}`: the nested Hash
# literal takes the stored value.

class Config
  def initialize(hash) = @hash = hash
  def [](k) = @hash[k]
  def get(k) = @hash[k]

  def via_index_dup(k)
    o = self[k].dup || {}
    o['E'] = true
    o
  end

  def via_getter(k)
    o = get(k)
    o['flag'] = :on
    o
  end

  def via_or(k)
    o = @hash[k] || {}
    o['f'] = 1.5
    o
  end

  def via_cond(k, alt)
    o = alt ? {} : get(k).clone
    o['s'] = 'str'
    o
  end
end

c = Config.new({ 'new' => { 'a' => 1 }, 'old' => { 'b' => 2 } })
p c.via_index_dup('new')
p c.via_index_dup('missing')
p c.via_getter('old')
p c.via_or('new')
p c.via_or('none')
p c.via_cond('old', false)
p c.via_cond('old', true)

def fetch_row(h, k) = h[k]
table = { 'x' => { 'n' => 1 } }
row = fetch_row(table, 'x')
row['label'] = 'X'
p row, table

class Store
  def initialize = @rows = { 'r' => { 'count' => 0 } }
  def row(k) = @rows[k]
  def touch(k)
    r = row(k)
    r['seen'] = nil
    r
  end
end
p Store.new.touch('r')

# A getter with a path that answers nil, a one-key dig, a chain of
# getters past any fixed depth, and a getter that recurses
class Deep
  def initialize = @h = { "a" => { "a" => 1 } }
  def maybe(k) = (@h[k] if k)
  def by_dig(k) = @h.dig(k)
  def g1(k) = @h[k]
  def g2(k) = g1(k)
  def g3(k) = g2(k)
  def g4(k) = g3(k)
  def g5(k) = g4(k)
  def g6(k) = g5(k)
  def walk(k, n) = n > 0 ? walk(k, n - 1) : @h[k]
  def via_maybe(k) = (o = maybe(k) || {}; o["m"] = :sym; o)
  def via_dig(k) = (o = by_dig(k) || {}; o["d"] = 2.5; o)
  def via_chain(k) = (o = g6(k) || {}; o["c"] = "str"; o)
  def via_walk(k) = (o = walk(k, 3) || {}; o["w"] = [1]; o)
end
d = Deep.new
p d.via_maybe("a")
p d.via_dig("a")
p d.via_chain("a")
p d.via_walk("a")
p d.via_maybe(nil)
