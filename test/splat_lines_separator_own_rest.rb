# s.lines(*a) with a separator, where a class of the program defines lines with
# a rest and keywords: a String answers for the separator.
class Src
  def lines(*a, **k) = [:lines, a, k]
end

def try
  p yield
rescue NoMethodError, ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

def do_lines(s, *a) = s.lines(*a)

[Src.new, "a-b\nc-", ""].each do |s|
  try { do_lines(s) }
  try { do_lines(s, "-") }
  try { do_lines(s, "") }
  try { do_lines(s, nil) }
  try { do_lines(s, 1) }
  try { do_lines(s, "a", "b") }
end
try { do_lines(3, "-") }

r = do_lines("x,y", ",")
r << "z"
p r, r.size
