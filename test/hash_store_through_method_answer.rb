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
