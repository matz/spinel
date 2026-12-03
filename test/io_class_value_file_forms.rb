# IO.read and the other IO forms that are File's (IO.read, IO.readlines,
# IO.write) on a boxed value that may hold the IO class: the arm for the
# class reads as File's, so a bad path raises File's TypeError, not a
# NoMethodError for the class.
path = "/tmp/sp_io_class_value_file_forms_#{Process.pid}.txt"
File.write(path, "ab\ncd\n")
r, w = IO.pipe
f = [r, 0][0]
f = [IO, 0][0] if ARGV.size == 0
p((f.read(1) rescue $!.class))
p f.read(path)
p f.readlines(path)
p((f.readlines(2) rescue $!.class))
r.close
w.close
File.delete(path)
