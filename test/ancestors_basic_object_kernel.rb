# A reopened BasicObject has no superclass to supply Kernel, so the include
# is listed.
class BasicObject; include ::Kernel; end
p BasicObject.ancestors
