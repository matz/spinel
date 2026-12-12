# `def $_.m` traces the one `new` its own frame's $_ holds. The class body's
# $_ and the method's are their own, so the top level's $_ has no write and
# is not one `new`: refused, as it was before $_ was traced per frame, rather
# than traced to the class body's D.new (or C that does not compile).
class C; end
class D; end
class X; $_ = D.new; end
def unused; $_ = C.new; end
def $_.m = 1
p $_.m
