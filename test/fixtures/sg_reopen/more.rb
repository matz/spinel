class Counter
  class << self
    @n ||= 0
    p @n += 1
  end
end
Tally = Counter
