class T; def z = 0; end
$keep = []
def keep(&b) = ($keep << b; nil)
def each_thing(&b) = ($keep << b; nil)
def each(&b) = ($keep << b; nil)
each { T.new.z }
each_thing { T.new.z }
keep { T.new.z }
class T; def z = 1; end
p $keep.map(&:call)
