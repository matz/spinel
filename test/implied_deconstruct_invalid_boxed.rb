# A missing method is a miss. An invalid answer raises at the pattern.
class P
  def deconstruct = block_given? ? yield : 7
  def deconstruct_keys(keys) = block_given? ? yield : 7
end
class Missing; end
a = [P.new, 0, Missing.new]
begin
  p(case a[0]; in [v] then v; else :no; end)
rescue TypeError => e
  puts e.message
end
begin
  p(case a[0]; in {b:} then b; else :no; end)
rescue TypeError => e
  puts e.message
end
p(case a[2]; in [v] then v; else :no; end)
p(case a[2]; in {b:} then b; else :no; end)

# Even a method with a statically non-Hash result must run.
class BadKeys
  def deconstruct_keys(keys)
    yield if block_given?
    puts "keys"
    7
  end
end
begin
  p(case [BadKeys.new, 0][0]; in {b:} then b; else :no; end)
rescue TypeError => e
  puts e.message
end
