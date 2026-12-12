# A call on a boxed File with a count its method does not take raises CRuby's
# ArgumentError with the method's range, as the typed receiver does; Spinel
# raised NoMethodError ("undefined method 'flock' for an instance of File").
# The IO beside it, the standard output, still raises NoMethodError for a
# method only File has, and a File::Stat answers its own methods.
def try(label)
  r = yield
  p [label, :ran, r]
rescue ArgumentError => e
  p [label, e.class, e.message]
rescue NoMethodError => e
  p [label, e.class]
end

f = File.open(__FILE__)
x = [f, $stdout, File.stat(__FILE__), :x]
fi, io, st = (0...3).map { |i| x[i + ARGV.size] }

try(:file_path1) { fi.path(1) }
try(:file_flock0) { fi.flock }
try(:file_size1) { fi.size(1) }
try(:file_getc1) { fi.getc(1) }
try(:file_eof1) { fi.eof(1) }
try(:file_lineno1) { fi.lineno(1) }
try(:file_eq2) { fi.==(1, 2) }
try(:file_nil1) { fi.nil?(1) }
try(:io_flock0) { io.flock }
try(:io_path1) { io.path(1) }
try(:stat_size) { st.size > 0 }
try(:stat_file) { st.file? }

p File.basename(fi.path), fi.getc, fi.lineno, fi.eof, fi.nil?
f.close
