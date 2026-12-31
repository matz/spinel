class Record
  attr_reader :number
  def initialize(number)
    @number = number
  end
end

def batch(n)
  records = Array.new(n) { |i| Record.new(i) }
  records.last
end

saved = []
3.times do
  saved << batch(3000)
  GC.start
  saved << batch(8)
  GC.start
end
12.times { GC.start }
p saved.map(&:number)
