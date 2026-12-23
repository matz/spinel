class Conn
  def run
    Fiber.yield "paused"
    shake
  end
  def shake = puts("old shake")
end
f = Fiber.new { Conn.new.run }
puts f.resume
class Conn
  def run = shake
  def shake = puts("new shake")
end
f.resume

def step(y)
  y << 1
  tick
end
def tick = puts("old tick")
e = Enumerator.new { |y| step(y); y << 2 }
p e.next
def step(y) = nil
def tick = puts("new tick")
p e.next

class Calm
  def go = ping
  def ping = puts("calm old")
end
Calm.new.go
class Calm
  def go = ping
  def ping = puts("calm new")
end
Calm.new.go
