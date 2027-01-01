def held_by_fiber(z)
  a = [3, 1, 2, 2]
  c = Fiber.new { a }.resume
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

def held_by_thread(z)
  a = [3, 1, 2, 2]
  c = Thread.new { a }.value
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

held_by_fiber(nil)
held_by_fiber(1)
held_by_thread(nil)
held_by_thread(1)
