require "tempfile"
# A call on a value whose class is known late is split for a class with a
# method_missing. Where the value turns out to be a File, a Mutex or another
# of the runtime's own, the arm for that class never runs.
class Example
  def method_missing(name, *args) = name == :skip ? args : super
  def respond_to_missing?(name, _all = false) = name == :skip
end
p Example.new.skip(1)

def write(io) = io.instance_of?(Example) ? io.method_missing(:write, "a") : io.write("abc")
def locked(lock) = lock.instance_of?(Example) ? lock.method_missing(:locked?) : lock.locked?
def alive(thread) = thread.instance_of?(Example) ? thread.method_missing(:value) : thread.value
def size(queue) = queue.instance_of?(Example) ? queue.method_missing(:size) : queue.size
def call(run) = run.instance_of?(Example) ? run.method_missing(:call) : run.call
def year(time) = time.instance_of?(Example) ? time.method_missing(:year) : time.year
def pick(random) = random.instance_of?(Example) ? random.method_missing(:rand) : random.rand(1)
def group(match) = match.instance_of?(Example) ? match.method_missing(:pre) : match[0]
def ends(range) = range.instance_of?(Example) ? range.method_missing(:last) : range.last
def source(regexp) = regexp.instance_of?(Example) ? regexp.method_missing(:source) : regexp.source
def message(error) = error.instance_of?(Example) ? error.method_missing(:message) : error.message
def ahead(list) = list.instance_of?(Example) ? list.method_missing(:next) : list.next
def owner(found) = found.instance_of?(Example) ? found.method_missing(:arity) : found.arity
p Tempfile.create("mm") { |file| write(file) }
p locked(Mutex.new)
p alive(Thread.new { 4 })
p size(Queue.new)
p call(-> { 5 })
p year(Time.at(0).utc)
p pick(Random.new(1))
p group("abc".match(/b/))
p ends(1..6)
p source(/x+/)
p message(ArgumentError.new("late"))
p ahead([7, 8].each)
p owner("a".method(:center))

begin
  Mutex.new.method_missing(:other)
rescue NoMethodError => e
  p e.class
end
