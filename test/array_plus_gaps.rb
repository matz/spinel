def copy_plus_write(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = [1, 2]
  b += a
  i = 0
  while i < b.size
    v = b[i]
    p v
    i += 1
  end
end
copy_plus_write(nil)
copy_plus_write(1)

class Buffer
  def merge(z)
    a = [3, 1, 2, 2]
    c = a
    c[c.size + 2] = 9 if z
    @b = [1, 2]
    @b |= a
    i = 0
    while i < @b.size
      v = @b[i]
      p v
      i += 1
    end
  end
end
Buffer.new.merge(1)
