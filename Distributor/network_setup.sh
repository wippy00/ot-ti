#!/bin/bash
echo "Stopping Previous Net"
sudo ot-ctl thread stop
sleep 1
sudo ot-ctl ifconfig down
sleep 1
sudo ot-ctl log level 5
echo "Creating new Dataset"
sudo ot-ctl dataset init new
sleep 1
sudo ot-ctl dataset panid 0x1234
sleep 1
sudo ot-ctl dataset extpanid 1111111122222222
sleep 1
sudo ot-ctl dataset channel 14
sleep 1
sudo ot-ctl dataset networkname OADDemo
sleep 1
sudo ot-ctl dataset meshlocalprefix fd30:93d7:9154:b7c2::
sleep 1
sudo ot-ctl dataset networkkey 00112233445566778899AABBCCDDEEFF
sleep 1
sudo ot-ctl dataset pskc -p DWNLD1
sleep 1
echo "Activating dataset commit"
sudo ot-ctl dataset commit active
sleep 1
sudo ot-ctl ifconfig up
sleep 1
sudo ot-ctl thread start
sleep 1
echo "Network Started"
sudo ot-ctl netdata register
sleep 20
sudo ot-ctl state leader
sleep 10
echo "BorderRouter is Leader. Run ot-ctl for coap oad handling"

