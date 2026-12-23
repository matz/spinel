class Regexp
  begin
    def desc = "re"
  end
  ENABLED = true
  if self == Regexp && ENABLED && ARGV.empty?
    def marked = "yes"
  end
  if !ARGV.empty?
    def skipped = "unexpected"
  end
end

p(/a/.desc)
p(/a/.marked)
begin
  p(/a/.skipped)
rescue NoMethodError => e
  p e.class
end
