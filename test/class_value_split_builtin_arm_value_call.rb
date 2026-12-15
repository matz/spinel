# A call on a value that may be a builtin class object is split per class
# (`holder.now` with holder `Time` or a Board): Time's arm is `Time.now`, and
# a call made on its answer, `Time.now[:error] = v`, runs only where holder is
# Time. Time has no []=, and the compiler refused the whole program for it.
# The call now raises where it runs, as CRuby's does: NoMethodError, after the
# receiver, the arguments (in order) and the `&expr` are evaluated.
class Notes
  def initialize
    @values = {}
  end

  def []=(key, value)
    @values[key] = value
  end

  def values
    @values
  end

  def put(key, value, &blk)
    @values[key] = value
  end
end

class Board
  def initialize
    @notes = Notes.new
  end

  def now
    @notes
  end
end

def message(text)
  puts "evaluated #{text}"
  text
end

holder = [Time, Board.new][ARGV.size + 1]
holder.now[:error] = message("read-only")
p holder.now.values

begin
  other = [Time, Board.new][ARGV.size]
  other.now[:error] = message("on Time")
rescue NoMethodError => e
  puts e.message
end

begin
  other = [Time, Board.new][ARGV.size]
  other.now.[]=(message("first"), [message("second")])
rescue NoMethodError => e
  puts e.message
end

begin
  other = [Time, Board.new][ARGV.size]
  other.now.put(message("key"), (20000.times.map { |i| i.to_s }; message("collected")), &(message("block"); nil))
rescue NoMethodError => e
  puts e.message
end
