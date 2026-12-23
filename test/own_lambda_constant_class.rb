# A program's own `lambda` may return a class, so its constant is left as one
# that may be a class.
def lambda = String

Target = lambda { }

p Target, Target == String
