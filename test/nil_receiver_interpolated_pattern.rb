# A nil receiver runs ahead of an interpolated pattern, and a chain of &. on nil builds
def pn = (puts "pn"; "a")
def rv = (puts "recv"; nil)
p rv =~ /#{pn}/
p rv !~ /#{pn}/
def rw = (puts "recv"; "xa")
p rw =~ /#{pn}/
s = nil
p s&.tr("a", "b")&.gsub(/#{pn}/, "y")
p s&.upcase&.sub("a", "y")
