# The block argument of the mixin runs first, in a method nothing calls. (CRuby prints nothing.)
def unused = Class.new { include 3, &puts(:ran) }
