# A private (or protected) method taking `**attrs`, reached through a boxed
# receiver from a site with Symbol keys and from one whose `**opts` has
# other keys: the entry's NoMethodError arm stages the keyword Hash on the
# exception (#args) as the Symbol-keyed kind, where the entry's keywords are
# the general Hash, and the C did not compile. It reads the kind the entry
# has.

class Gadget
  def order(h)
    h.size
  end

  def rank(h)
    h.size
  end
end

def poke(x)
  x.order(name: :asc)
rescue NoMethodError => e
  [e.message, e.args]
end

def poke_opts(x, opts)
  x.order(**opts)
rescue NoMethodError => e
  [e.message, e.args]
end

def rank_opts(x, opts)
  x.rank(**opts)
rescue NoMethodError => e
  [e.message, e.args]
end

p poke(Gadget.new)
p rank_opts(Gadget.new, { 1 => 2 })

class Widget
  def order(**attrs)
    attrs.size
  end
  private :order

  def rank(**attrs)
    attrs.size
  end
  protected :rank
end

p poke(Widget.new)
p poke_opts(Widget.new, { "name" => :asc })
p poke_opts(Widget.new, {})
p rank_opts(Widget.new, { 1 => 2, k: 3 })
