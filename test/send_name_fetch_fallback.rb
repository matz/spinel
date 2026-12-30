# A fetch fallback (block, second argument, splat, or block arg) and a
# multiple-assignment constant write building a name reach computed-name
# dispatch even without any unrelated store or append in the program.
class Target
  def foo = :got_foo
  def bar = :got_bar
  def baz = :got_baz
  def raise(*) = "rab".reverse

  def shadowed_raise
    name = T_ARR.fetch(9) { raise "missing" }
    send(name)
  end
end

T_ARR = [:foo].freeze
T_HASH = { "a" => :foo }.freeze
T_MASGN = [:foo].freeze
T_MASGN, _ignored = [:"b#{'a'}r"], nil
T_CSET = [:foo].freeze
Object.send(:const_set, :T_CSET, ["rab".reverse.to_sym])

t = Target.new
p t.send(T_ARR.fetch(0))
p t.send(T_ARR.fetch(9) { "rab".reverse })
p t.send(T_ARR.fetch(9, "rab".reverse))
p t.send(T_ARR.fetch(9) { next "rab".reverse if true; raise TypeError })
p t.send(T_ARR.fetch(9) { break "rab".reverse if true; raise TypeError })
p t.send(T_HASH.fetch("rab".reverse) { |k| k })
blk = ->(_) { "rab".reverse }
p t.send(T_ARR.fetch(9, &blk))
args = [9, "rab".reverse]
p t.send(T_ARR.fetch(*args))
p t.shadowed_raise
p t.send(T_ARR.fetch(9, :baz))
p t.send(T_ARR.fetch(9) { :baz })
p t.send(T_MASGN.first)
p t.send(T_CSET.first)
