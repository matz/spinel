# a throw's value lives while an ensure on its way runs another fiber
def filler = Array.new(200) { |i| ["filler", "text #{i}"] }.size

def thrown(n)
  catch(:out) do
    begin
      throw :out, ["thrown", "value #{n}"]
    ensure
      Fiber.new { filler; Fiber.yield 1; 2 }.resume
      GC.start
      filler
    end
  end
end

5.times { |n| p thrown(n) }

def nested(n)
  catch(:outer) do
    begin
      throw :outer, ["outer", "value #{n}"]
    ensure
      fiber = Fiber.new do
        filler
        Fiber.yield thrown(n + 10)
        GC.start
        filler
      end
      p fiber.resume
      fiber.resume
    end
  end
end

3.times { |n| p nested(n) }
