# As const_early_builtin_constructor, for the builder of a class: `define`
# is a class method's name alone.
def Data.define(*names)
  defined?(CEBD_LATE) ? CEBD_LATE : -1
end

CEBD_RESULT = Data.define(:a)
CEBD_LATE = 5
p CEBD_RESULT, CEBD_LATE
