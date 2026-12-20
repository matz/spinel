class MyDate
  def initialize(d)
    @d = d
  end

  def +(n)
    @d + n
  end

  def self.rfc2822(s)
    "date:#{s}"
  end
end
