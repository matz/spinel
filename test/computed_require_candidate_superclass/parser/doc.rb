module Doc
  module Parser
    class Doc
      include ::Doc
      STOP = /doc/
      def stop = self.class::STOP
    end
    class Other < Doc
      STOP = /other/
    end
  end
end
