#! /usr/bin/env python

from numpy.testing import TestCase

class aubiomodule_test_case(TestCase):

    def test_import(self):
        """ try importing aubio """
        import aubio

    def test_version(self):
        """ test aubio.version is a release version, whatever its major """
        import aubio
        self.assertRegex(aubio.version, r'^\d+\.\d+\.\d+')

if __name__ == '__main__':
    from unittest import main
    main()
