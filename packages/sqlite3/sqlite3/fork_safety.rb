# frozen_string_literal: true

module SQLite3
  # based on Rails's active_support/fork_tracker.rb
  module ForkSafety
    module CoreExt # :nodoc:
      def _fork
        pid = super
        if pid == 0
          ForkSafety.discard
        end
        pid
      end
    end

    # The tracker holds each Database itself, where the gem holds a WeakRef
    # of it. Spinel's WeakRef is not weak (the collector hands out no weak
    # references), so the wrapper kept the Database alive just the same,
    # and it is a Delegator: every method of Database stays reachable
    # through its forwarding, which made each program that requires sqlite3
    # compile all of them. Database#close takes a writable connection off
    # the tracker (untrack), which is what releases it.
    @databases = {}
    @mutex = Mutex.new
    @suppress = false

    class << self
      def hook! # :nodoc:
        ::Process.singleton_class.prepend(CoreExt)
      end

      def track(database) # :nodoc:
        @mutex.synchronize do
          @databases[database.__id__] = database
        end
      end

      def untrack(database) # :nodoc:
        @mutex.synchronize do
          @databases.delete(database.__id__)
        end
      end

      def discard # :nodoc:
        warned = @suppress
        # In the child, close the inherited connections against a fresh tracker.
        databases = @databases
        @databases = {}
        @mutex = Mutex.new
        databases.each_value do |db|
          unless db.closed? || db.readonly?
            unless warned
              # If you are here, you may want to read
              # https://github.com/sparklemotion/sqlite3-ruby/pull/558
              warn("Writable sqlite database connection(s) were inherited from a forked process. " \
                   "This is unsafe and the connections are being closed to prevent possible data " \
                   "corruption. Please close writable sqlite database connections before forking.",
                uplevel: 0)
              warned = true
            end
            db.close
          end
        end
      end

      # Call to suppress the fork-related warnings.
      def suppress_warnings!
        @suppress = true
      end
    end
  end
end

SQLite3::ForkSafety.hook!
