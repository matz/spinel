# A module's `def method(n)` whose super is Kernel#method, while another
# class of the program, no includer's superclass, defines its own method.
module Hook
  def method(n)
    super
  end
end
class H; include Hook; def keep(x) = x * 4; end
p H.new.method(:keep).call(2)
p H.new.method(:keep).owner
class Other
  def method(n) = "other #{n}"
end
p Other.new.method(:z)
