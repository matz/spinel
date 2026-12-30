# Rational has the method before Range and Integer install their own.
class Rational
  def tagged(*) = :rational
end

def install
  Range.class_eval do
    def tagged(*) = "range #{first}"
  end
  Integer.class_eval do
    def tagged(*) = :integer
  end
end

def tags(v)
  [v.respond_to?(:tagged), v.respond_to?(:tagged, true), (v.tagged rescue $!.class)]
end

values = [(1..3), 5, 3r, /x/, :a, nil, Object.new]
values.each { |v| p tags(v) }
install
values.each { |v| p tags(v) }
