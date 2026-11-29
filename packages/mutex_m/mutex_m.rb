#   mutex_m.rb -
#       $Release Version: 3.0$
#       $Revision: 1.7 $
#       Original from mutex.rb
#       by Keiju ISHITSUKA(keiju@ishitsuka.com)
#       modified by matz
#       patched by akira yamada
#
# Spinel's version of the mutex_m gem 0.3.0 -- see README.md for what
# changed and why.
#
# == Usage
#
#   require "mutex_m"
#   class SyncObj
#     include Mutex_m
#   end
#   obj = SyncObj.new
#   obj.synchronize { ... }   # also lock, unlock, try_lock, locked?, sleep
#
module Mutex_m

  VERSION = "0.3.0"

  # serializes the first-use creation of each includer's mutex (__mu_mutex)
  MU_SETUP_LOCK = Thread::Mutex.new

  # See Thread::Mutex#synchronize
  def mu_synchronize
    __mu_mutex.synchronize { yield }
  end

  # See Thread::Mutex#locked?
  def mu_locked?
    __mu_mutex.locked?
  end

  # See Thread::Mutex#try_lock
  def mu_try_lock
    __mu_mutex.try_lock
  end

  # See Thread::Mutex#lock
  def mu_lock
    __mu_mutex.lock
  end

  # See Thread::Mutex#unlock
  def mu_unlock
    __mu_mutex.unlock
  end

  # See Thread::Mutex#sleep
  def sleep(timeout = nil)
    __mu_mutex.sleep(timeout)
  end

  # spinel: the gem aliases these into each includer from an
  # append_features / prepend_features hook (Mutex_m.define_aliases); here
  # they are the module's own, which an includer reaches the same way.
  alias locked? mu_locked?
  alias lock mu_lock
  alias unlock mu_unlock
  alias try_lock mu_try_lock
  alias synchronize mu_synchronize

  private

  def mu_initialize # :nodoc:
    @_mutex = Thread::Mutex.new
  end

  # spinel: the gem makes the mutex in an initialize(*args) that it puts in
  # front of the includer's (mu_initialize, then super); here it is made on
  # first use, so an includer's own initialize needs no super. The first
  # use is serialized: two threads making one each would lock different
  # mutexes. A caller that reads it unset takes the lock and looks again.
  def __mu_mutex
    m = @_mutex
    return m if m
    MU_SETUP_LOCK.synchronize { @_mutex ||= Thread::Mutex.new }
  end
end
