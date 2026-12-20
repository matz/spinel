# Creation can precede undef or happen while each is missing. Every
# walk reads the version that is live when the Enumerator resumes.
early = (1..3).map
p early.to_a
class Range
  undef each
end
begin
  p early.to_a
rescue NoMethodError => e
  p e.name
end
late = (4..5).map
window = (4..5).each_slice(2)
class Range
  if ARGV.empty?
    def each
      yield 42
    end
  end
end
p early.to_a, late.to_a, window.to_a
p (1..2).map { |x| x + 1 }
