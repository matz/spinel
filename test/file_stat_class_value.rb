# File::Stat and File::Constants are values: the class of a stat's answer,
# a kind to test with is_a?, === and when, a Hash key. They were names the
# program could not read (NameError), and a stat answered false to
# is_a?(File::Stat) and fell past `when File::Stat`. Process::Status === x
# raised NotImplementedError.
p File::Stat, File::Stat.name, File::Stat.class, File::Stat.to_s, "#{File::Stat}"
p File::Constants, File::Constants.name, File::Constants.class
p defined?(File::Stat), defined?(File::Constants)
p File::Stat.superclass, File::Stat.instance_of?(Class), File::Stat <= Object, File::Stat < IO
p File::Stat.ancestors.take(3), File::Stat < Comparable
p File.ancestors.take(4), File.ancestors.include?(File::Constants), IO.ancestors.include?(File::Constants)
p File::Stat.new(__FILE__).size == File.stat(__FILE__).size

s = File.stat(__FILE__)
l = File.lstat(__FILE__)
f = File.open(__FILE__)
[s, l, f].each do |x|
  p [x.is_a?(File::Stat), x.is_a?(File), x.is_a?(IO), x.is_a?(Comparable), x.is_a?(Object), x.is_a?(Enumerable), x.is_a?(Kernel)]
  p [x.instance_of?(File::Stat), x.instance_of?(File), x.kind_of?(File::Stat)]
  p [File::Stat === x, File === x, IO === x, Comparable === x, Enumerable === x]
  r = case x
      when File::Stat then :stat
      when File then :file
      else :other
      end
  p r
  p x.class, x.class.ancestors.take(3)
end
p s.is_a?(File::Stat), s.is_a?(File), s.is_a?(IO), s.is_a?(Comparable), s.instance_of?(File::Stat), s.instance_of?(File)
p File::Stat === s, File === s, Comparable === s
p(case s when File::Stat then :stat else :other end)
p(case s when File then :file else :other end)
p(case s when Comparable then :cmp else :other end)
k = File::Stat
p k === s, s.is_a?(k), k == s.class, s.class == File::Stat, s.class.equal?(File::Stat)
v = [s, 1, f]
p v.map { |e| e.is_a?(File::Stat) }, v.map { |e| File::Stat === e }, v.map { |e| e.class }
p v.map { |e| e.is_a?(File) }, v.map { |e| e.is_a?(Comparable) }
p v.map { |e| case e when File::Stat then 1 when File then 2 else 3 end }
f.close
h = { File::Stat => 1, File => 2 }
p h[s.class], h[File], [File::Stat, File::Constants].include?(s.class)

# Process::Status in the same tests
p Process::Status === $?
system("true")
st = $?
p Process::Status === st, st.is_a?(Process::Status), st.instance_of?(Process::Status), st.class
p(case st when Process::Status then :status else :other end)
w = [st, 1]
p w.map { |e| Process::Status === e }, w.map { |e| e.is_a?(Process::Status) }
p w.map { |e| case e when Process::Status then 1 else 2 end }
ps = Process::Status
p ps === st, ps.name, Process::Status === 1, Process::Status === nil
