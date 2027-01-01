# warn(uplevel:) with a level computed at run time: the frames a literal
# level reaches are recorded the same way, and each level is resolved then.
$stderr = $stdout

def deprecate(msg, level)
  Kernel.warn(msg, uplevel: level)
end
def call_deprecate(level) = deprecate("call #{level}", level)
def outer(level) = call_deprecate(level)

outer(0)
outer(1)
outer(2)
outer(3)
outer(4)

level = 1
warn("top-level #{level}", uplevel: level)
warn("top-level zero", uplevel: 0)

def warn_default(msg, uplevel: 1)
  warn(msg, uplevel: uplevel)
end
def call_default
  warn_default("default")
  warn_default("two", uplevel: 2)
end
call_default

def in_each(level)
  [1].each { warn("each #{level}", uplevel: level) }
end
def call_each(level) = in_each(level)
call_each(1)
call_each(2)
call_each(3)
call_each(4)
call_each(5)

def nested(level)
  2.times {
    [1].each { Kernel.warn("nested #{level}", uplevel: level) }
  }
end
def call_nested(level) = nested(level)
call_nested(1)
call_nested(3)
call_nested(5)
call_nested(6)

def in_for(level)
  for i in [1]
    warn("for #{level}", uplevel: level)
  end
end
def call_for(level) = in_for(level)
call_for(1)
call_for(2)
call_for(3)
call_for(4)
call_for(5)

module Deprecation
  MESSAGES = { old: "old is deprecated" }.freeze
  def self.enabled?(version) = version == "1"
  def self.warn_for(key, version:, uplevel: 1)
    return unless enabled?(version)
    Kernel.warn(MESSAGES.fetch(key), uplevel: uplevel)
  end
end
def use_feature(version)
  Deprecation.warn_for(:old, version: version)
end
def feature_entry(version)
  use_feature(version)
  Deprecation.warn_for(:old, version: version, uplevel: 2)
end
use_feature("1")
use_feature("0")
feature_entry("1")

def check(label)
  yield
rescue Exception => e
  puts "#{label}: #{e.class}: #{e.message}"
end
def with_level(msg, level)
  warn(msg, uplevel: level)
end
check("nil") { with_level("nil level", nil) }
check("float") { with_level("float level", 1.9) }
check("string") { with_level("string level", "1") }
check("negative") { with_level("negative level", -1) }
def no_msg(level)
  warn(uplevel: level)
end
check("zero-no-msg") { no_msg(-1) }
