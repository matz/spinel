# CRuby 4.0's ::Ruby and its constants. The parser splices this file when
# the program names `Ruby`; a module the program opens is the same one.
module Ruby
  VERSION = RUBY_VERSION
  RELEASE_DATE = RUBY_RELEASE_DATE
  REVISION = RUBY_REVISION
  PLATFORM = RUBY_PLATFORM
  ENGINE = RUBY_ENGINE
  ENGINE_VERSION = RUBY_ENGINE_VERSION
  DESCRIPTION = RUBY_DESCRIPTION
  COPYRIGHT = RUBY_COPYRIGHT
  PATCHLEVEL = RUBY_PATCHLEVEL
end
