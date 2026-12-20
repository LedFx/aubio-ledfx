Frameworks for Xcode
--------------------

`Binary frameworks`_ are available and ready to use in your XCode project, for
`iOS`_ and `macOS`_.

#. Download and extract the corresponding ``framework.zip`` file from the `Download`_ page

#. Select **Build Phases** in your project setting and unfold **Link Binary with Libraries**

#. Add *AudioToolbox* and *Accelerate* system frameworks (or make sure they are listed)

#. Add ``aubio.framework`` from the unzipped ``framework.zip``

#. Include the aubio header in your code:

  * in C/C++:

  .. code-block:: c

    #include <aubio/aubio.h>

  * in Obj-C:

  .. code-block:: obj-c

    #import <aubio/aubio.h>

  * in Swift:

  .. code-block:: swift

    import aubio

Using aubio from swift
----------------------

Once you have downloaded and installed :ref:`aubio.framework
<xcode-frameworks-label>`, you sould be able to use aubio from C, Obj-C, and
Swift source files.


Here is a short example showing how to detect onsets in swift, one hop of
samples at a time (aubio reads no files: decode them with AVAudioFile):


  .. code-block:: swift

    import aubio

    let hop_size : uint_t = 512
    let input = new_fvec(hop_size)
    let output = new_fvec(1)
    let onset = new_aubio_onset("default", 1024, hop_size, 44100)
    // for each hop: copy hop_size samples into input, then
    aubio_onset_do(onset, input, output)
    if (fvec_get_sample(output, 0) != 0) {
        print("onset at", aubio_onset_get_last_s(onset), "s")
    }
    del_aubio_onset(onset)
    del_fvec(output)
    del_fvec(input)


.. _Binary frameworks: https://aubio.org/download
.. _iOS: https://aubio.org/download#ios
.. _macOS: https://aubio.org/download#osx
