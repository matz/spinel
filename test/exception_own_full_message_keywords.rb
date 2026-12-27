# The runtime's own rendering with keywords, where an exception class that is
# never raised defines the method: the receiver is read before the keywords,
# and the String is one the program may change.
class Full < StandardError
  def full_message(**) = +"full"
end

class Detail < StandardError
  def detailed_message(**) = +"detail"
end

begin
  raise "a"
rescue => e
  puts e.full_message(highlight: false, order: :top)
  puts e.detailed_message(highlight: false)
  begin
    e.full_message(highlight: 3)
  rescue ArgumentError => x
    puts x.message
  end
  begin
    e.detailed_message(highlight: 3)
  rescue ArgumentError => x
    puts x.message
  end
  s = e.detailed_message(highlight: false)
  s << "!"
  puts s
end
