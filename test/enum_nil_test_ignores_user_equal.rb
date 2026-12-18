# The builtins test an omitted optional argument with nil.equal?, the
# builtin's own identity test: an equal? the program defines does not
# answer it, as CRuby's C implementation calls none. Answering true let a
# false count through; answering false made find call a nil ifnone.
class Object
  def equal?(o)
    puts "equal? called"
    super
  end
end

$answer = true
class NilClass
  def equal?(o) = $answer
end

[true, false].each do |a|
  $answer = a
  p [1, 2].find { |x| x > 5 }
  p [1, 7].find { |x| x > 5 }
  p [1, 2].max_by { |x| x }
  p [1, 2].min_by { |x| x }
  p [1, 1].tally
  begin
    [1].max_by(false) { |x| x }
  rescue TypeError => e
    puts e.message
  end
  begin
    [1].tally(false)
  rescue TypeError => e
    puts e.message
  end
end
