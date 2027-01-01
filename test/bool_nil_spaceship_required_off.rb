# a required file's conditional reopening does not take the call
require_relative "bool_nil_spaceship_required_off/reopen"
p true <=> true
p nil <=> nil
p true <=> false
