# A bare super hands on the rest as the body left it, so a count CRuby would
# refuse stays refused.
class Plain
  def respond_to_missing?(*args)
    args << 1
    super
  end
end

p Plain.new.respond_to?(:q)
