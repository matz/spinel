require_relative "initguard"
p InitGuard::BODY, InitGuard::CLEANUP, InitGuard::RESULT
p defined?(InitGuard::FAILED)
