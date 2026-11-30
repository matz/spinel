# A call reads its arguments in order: a quotient or a modulo that raises
# ZeroDivisionError ahead of a class variable nothing assigns raises first,
# the call is never made, and a file it would open is left as it was. With no
# raising operand ahead of the read, NameError is the answer, and a Float
# quotient raises nothing.
require "tmpdir"

class Q
  def self.open_div(path, n) = File.open(path, 1 / n, encoding: @@unset) { |f| f.write("x") }
  def self.open_mod(path, n) = File.open(path, 1 % n, encoding: @@unset) { |f| f.write("x") }
  def self.open_lit(path) = File.open(path, 1 / 0, encoding: @@unset) { |f| f.write("x") }
  def self.open_kw(path, n) = File.open(path, mode: 1 / n, encoding: @@unset) { |f| f.write("x") }
  def self.new_div(path, n) = File.new(path, 1 / n, encoding: @@unset)
  def self.open_nested(path, n) = File.open(path, 2 * 3 + 1 / n, encoding: @@unset) { |f| f.write("x") }
  def self.open_float(path, n) = File.open(path, 1.0 / n, encoding: @@unset) { |f| f.write("x") }
  def self.open_plain(path) = File.open(path, "w", encoding: @@unset) { |f| f.write("x") }
  def self.open_read(path, n) = File.open(path, 1 / n, encoding: @@seen) { |f| f.read }
  @@seen = "BINARY"
  def open_div(path, n) = File.open(path, 1 / n, encoding: @@unset) { |f| f.write("x") }
  def open_plain(path) = File.open(path, "w", encoding: @@unset) { |f| f.write("x") }
end

path = File.join(Dir.tmpdir, "spinel_cvar_read_after_raising_operand.txt")
File.write(path, "keep")
runs = [
  -> { Q.open_div(path, 0) }, -> { Q.open_mod(path, 0) }, -> { Q.open_lit(path) },
  -> { Q.open_kw(path, 0) }, -> { Q.new_div(path, 0) }, -> { Q.open_nested(path, 0) },
  -> { Q.open_float(path, 0) }, -> { Q.open_plain(path) }, -> { Q.open_read(path, 0) },
  -> { Q.new.open_div(path, 0) }, -> { Q.new.open_plain(path) },
]
runs.each do |run|
  begin
    p run.call
  rescue NameError, ZeroDivisionError, TypeError => e
    p e.class
  end
  p File.read(path)
end
File.delete(path)
