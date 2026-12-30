# a def written after the call on the same line is not yet there; one written
# before it on the same line is
def before; true <=> true; end; p before; class Object; def <=>(o) = 3; end
p true <=> true
