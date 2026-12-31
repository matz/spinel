# A multiple assignment whose right-hand side is a call of a method that
# compiles to a C void function (every path raises) runs the call before any
# target is stored: its NameError propagates and the targets keep their old
# values. The same holds for a call directly on a constant defined nowhere,
# while a call that returns an Array still destructures normally.
class MasgnVoidCaller
  def via_helper(token)
    a = :old_a
    b = :old_b
    begin
      a, b = helper(token)
    rescue NameError => e
      [e.class, a, b]
    end
  end

  def direct(token)
    c = :old_c
    d = :old_d
    begin
      c, d = MissingJwt.decode(token)
    rescue NameError => e
      [e.class, c, d]
    end
  end

  private

  def helper(token)
    MissingJwt.decode(token)
  end
end

module PresentJwt
  def self.decode(token)
    [token, :header]
  end
end

class MasgnPresentCaller
  def verify(token)
    a, b = helper(token)
    [a, b]
  end

  private

  def helper(token)
    PresentJwt.decode(token)
  end
end

p MasgnVoidCaller.new.via_helper("x")
p MasgnVoidCaller.new.direct("y")
p MasgnPresentCaller.new.verify("z")
