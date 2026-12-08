# A method whose last statement is a while or until answers nil, as one
# ending in `nil` does: where no caller reads its value it is a void
# function, `-> void` or not, rather than one returning a boxed nil
# (infer-test checks the C). A row loader fills its columns this way.
class Loader
  #: (Array[String] fields, Array[Array[Float]] columns) -> void
  def self.load_row(fields, columns)
    k = 0
    while k < fields.length
      f = fields[k]
      columns[k] << (f == "" ? Float::NAN : f.to_f)
      k += 1
    end
  end

  def self.scale(col, by)
    i = 0
    until i >= col.length
      col[i] = col[i] * by
      i += 1
    end
  end

  def self.drain(col)
    begin
      col.pop
    end while col.length > 2
  end

  def self.pad(col, n)
    col << 0.0 while col.length < n
  end
end

columns = [Array.new(0, 0.0), Array.new(0, 0.0)]
Loader.load_row(["1.5", "2"], columns)
Loader.load_row(["", "4.25"], columns)
Loader.load_row(["7", "8"], columns)
Loader.scale(columns[1], 2.0)
Loader.drain(columns[1])
Loader.pad(columns[0], 5)
p columns[0].length, columns[0][0], columns[0][1].nan?
p columns[1]
