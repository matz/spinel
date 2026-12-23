# spinel: reject-unsupported: which reads self, called on another receiver than main
# A send reaches a private top-level def on any receiver, which CRuby runs
# with that receiver as self: here it answers nil. Spinel's lowering of the
# def has main's self only, so it answered main's @foo, 1; it is refused.
def foo = @foo
@foo = 1
p "s".send(:foo)
