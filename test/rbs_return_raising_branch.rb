class Report; end

class Check
  def check(ok, msg) = (raise ArgumentError, msg unless ok; true)

  def verify(ok, msg)
    raise ArgumentError, msg unless ok
    true
  end

  #: (bool) -> Report
  def find(ok)
    if ok
      Report.new
    else
      check(false, "none")
    end
  end

  #: (bool) -> Report
  def find_verified(ok)
    if ok
      Report.new
    else
      verify(false, "none")
    end
  end
end

p Check.new.find(true).class
p Check.new.find_verified(true).class
begin
  Check.new.find(false)
rescue ArgumentError => e
  p e.message
end

class A
  def chk(ok) = (raise "a" unless ok; :a)
  def run = chk(false)
end

class B < A
  def chk(ok) = :b_no_raise
end

p B.new.run

class A2
  def chk2(ok) = (raise "a" unless ok; :a)
  def run = chk2(false)
end

a = A2.new
def a.chk2(ok) = :singleton
p a.run
